export module GW2Viewer.Data.Text.Manager;
import GW2Viewer.Common;
import GW2Viewer.Common.FourCC;
import GW2Viewer.Data.Encryption;
import GW2Viewer.Data.Encryption.RC4;
import GW2Viewer.Utils.Async.ProgressBarContext;
import GW2Viewer.Utils.String;
import std;
import magic_enum;
import <boost/container/static_vector.hpp>;
import <boost/thread/locks.hpp>;
import <boost/thread/shared_mutex.hpp>;

export namespace GW2Viewer::Data::Text
{

union Variants
{
    static constexpr auto MaxSize = (size_t)Race::Max * (size_t)Sex::None;
    struct RaceVoices
    {
        uint32 Male, Female;
    };

    struct
    {
        RaceVoices Asura, Charr, Human, Norn, Sylvari;
    };
    std::array<RaceVoices, (size_t)Race::Max> Races;
    std::array<uint32, MaxSize> Voices;

    Encryption::Status GetStatus() const;
    boost::container::static_vector<Encryption::Status, MaxSize> GetStatuses() const;
};
static_assert(sizeof(Variants) == sizeof(uint32) * Variants::MaxSize);

class Manager
{
public:
    bool IsLoaded(Language language) const { return m_languageLoaded[language]; }
    void Load(Utils::Async::ProgressBarContext& progress);
    void LoadLanguage(Language language, Utils::Async::ProgressBarContext& progress);
    bool NeedsLanguage(Language language) const;

    auto GetMaxID() const { return m_maxID; }
    bool WipeCache(uint32 stringID)
    {
        if (stringID >= m_maxID)
            return false;

        bool result = false;
        uint32 const fileIndex = stringID / m_stringsPerFile;
        uint32 const stringIndex = stringID % m_stringsPerFile;
        for (auto& files : m_stringsFiles)
            if (fileIndex < files.size())
                result |= files[fileIndex].Wipe(stringIndex);

        return result;
    }
    std::pair<std::wstring const*, Encryption::Status> Get(uint32 stringID)
    {
        auto const& [string, normalized, status] = GetStringImpl(stringID);
        switch (status)
        {
            using enum Encryption::Status;
            case Unencrypted:
            case Decrypted:
                return { &string, status };
            case Missing:
            case Encrypted:
            default:
                return { nullptr, status };
        }
    }
    std::pair<std::wstring const*, Encryption::Status> GetNormalized(uint32 stringID)
    {
        auto const& [string, normalized, status] = GetStringImpl(stringID);
        switch (status)
        {
            using enum Encryption::Status;
            case Unencrypted:
            case Decrypted:
                return { &normalized, status };
            case Missing:
            case Encrypted:
            default:
                return { nullptr, status };
        }
    }

    auto GetVariants(uint32 stringID) const
    {
        auto const itr = m_variants.find(stringID);
        return itr != m_variants.end() ? &itr->second : nullptr;
    }
    auto GetVoice(uint32 stringID) const
    {
        auto const itr = m_voices.find(stringID);
        return itr != m_voices.end() ? itr->second : 0;
    }

    auto GetStringsThatCanDecryptInto(std::wstring_view decryptedText, Language language)
    {
        std::unordered_set<uint32> results;
        for (auto const header = CalculateEncryptedStringHeader(decryptedText); auto&& [fileIndex, file] : m_stringsFiles[language] | std::views::enumerate)
            file.GetStringsThatCanDecryptInto(header, fileIndex * m_stringsPerFile, results);
        return results;
    }

private:
    uint32 m_stringsPerFile = 0;
    uint32 m_maxID = 0;
    std::unordered_map<Language, std::vector<uint32>> m_fileIDs;
    std::unordered_map<uint32, Variants> m_variants;
    std::unordered_map<uint32, uint32> m_voices;

    #pragma pack(push, 1)
    struct StringHeader
    {
        uint16 bytes;
        uint16 rangeBase; // Name unverified
        uint16 rangeBits;

        bool operator==(StringHeader const&) const = default;
    };
    #pragma pack(pop)
    class StringsFile
    {
    public:
        using TCache = std::tuple<std::wstring, std::wstring, Encryption::Status>;

        StringsFile(std::vector<byte>&& data, Language lang, uint32 fileIndex, uint32 stringsPerFile) : Data(std::move(data))
        {
            if (*(fcc*)Data.data() != fcc::strs)
                return;
            Strings.resize(stringsPerFile);
            uint32 offset = sizeof(fcc);
            for (auto& string : Strings)
            {
                string = (Entry const*)&Data[offset];
                offset += string->header.bytes;
            }
            //assert(offset == Data.size() - 2);
            //assert((pf::Language&)Data[offset++] == lang);
            //assert(Data[offset] == fileIndex % std::numeric_limits<byte>().max());
        }
        StringsFile(StringsFile const& source) : Data(source.Data), Strings(Strings) { }
        StringsFile(StringsFile&& source) : Data(std::move(source.Data)), Strings(std::move(source.Strings)) { }

        inline static TCache const Missing { { }, { }, Encryption::Status::Missing };
        inline static TCache const Encrypted { { }, { }, Encryption::Status::Encrypted };

        TCache const& Get(uint32 stringIndex, std::optional<uint64> decryptionKey = { })
        {
            if (Strings.empty())
                return Missing;

            assert(stringIndex < Strings.size());
            boost::upgrade_lock readLock(CacheLock);
            auto itr = Cache.find(stringIndex);
            if (itr == Cache.end())
            {
                boost::upgrade_to_unique_lock _(readLock);
                auto const& entry = Strings[stringIndex];
                if (entry->IsEncrypted() && !decryptionKey)
                    return Encrypted;
                auto string = entry->Get(std::move(decryptionKey));
                auto normalized = Utils::String::Uppercased(string);
                Utils::String::ReplaceAll(normalized, L"\r", LR"(\R)");
                Utils::String::ReplaceAll(normalized, L"\n", LR"(\N)");
                itr = Cache.try_emplace(stringIndex, std::move(string), std::move(normalized), entry->IsEncrypted() ? Encryption::Status::Decrypted : Encryption::Status::Unencrypted).first;
            }
            return itr->second;
        }
        bool Wipe(uint32 stringIndex)
        {
            if (Strings.empty())
                return false;

            assert(stringIndex < Strings.size());
            boost::upgrade_lock readLock(CacheLock);
            if (auto const itr = Cache.find(stringIndex); itr != Cache.end())
            {
                boost::upgrade_to_unique_lock _(readLock);
                Cache.erase(itr);
                return true;
            }
            return false;
        }

        void GetStringsThatCanDecryptInto(StringHeader const& header, uint32 baseStringID, std::unordered_set<uint32>& strings) const
        {
            for (auto const& [index, string] : Strings | std::views::enumerate)
                if (string->header == header)
                    strings.emplace(baseStringID + index);
        }

    private:
        #pragma pack(push, 1)
        struct Entry
        {
            StringHeader header;
            union
            {
                byte EncryptedData[];
                wchar_t String[];
            };

            [[nodiscard]] bool IsEncrypted() const { return header.rangeBase || header.rangeBits != 8 * sizeof(wchar_t); }
            [[nodiscard]] std::wstring Get(std::optional<uint64> decryptionKey = { }) const
            {
                return IsEncrypted()
                    ? Decrypt(*decryptionKey)
                    : std::wstring(String, (header.bytes - offsetof(Entry, String)) / 2);
            }
            [[nodiscard]] std::wstring Decrypt(uint64 decryptionKey) const
            {
                return DecryptString({ EncryptedData, header.bytes - offsetof(Entry, EncryptedData) }, decryptionKey, header.rangeBase - 1, header.rangeBits);
            }
        };
        #pragma pack(pop)

        std::vector<byte> Data;
        std::vector<Entry const*> Strings;
        std::unordered_map<uint32, TCache> Cache;
        boost::shared_mutex CacheLock;
    };
    magic_enum::containers::array<Language, std::vector<StringsFile>> m_stringsFiles;
    magic_enum::containers::array<Language, bool> m_languageLoaded;
    StringsFile::TCache const& GetStringImpl(uint32 stringID);
    static constexpr std::wstring_view EncryptionAlphabet = L"0123456strnum()[]<>%#/:-'\" ,.!\n\0";
    static StringHeader CalculateEncryptedStringHeader(std::wstring_view const plainText)
    {
        StringHeader header { sizeof(StringHeader), 0xFFFF, 5 };
        if (plainText.empty())
            return header;

        for (auto const c : plainText)
            if (c && EncryptionAlphabet.find(c) == std::wstring_view::npos)
                if (header.rangeBase > (uint16)c)
                    header.rangeBase = (uint16)c;

        uint16 const decryptionOffset = header.rangeBase - 1;

        uint32 maxValue = 0;
        for (auto const c : plainText)
        {
            uint32 value;
            if (!c)
                value = 0;
            else if (auto const pos = EncryptionAlphabet.find(c); pos != std::wstring_view::npos)
                value = (uint32)pos + 1;
            else
            {
                value = (uint32)c - decryptionOffset + (uint32)EncryptionAlphabet.size();
                if (maxValue < value)
                    maxValue = value;
            }
        }

        header.rangeBits = maxValue ? (uint16)std::bit_width(maxValue) : 5;
        header.bytes += (plainText.size() * header.rangeBits + 7) / 8;
        return header;
    }
    static std::vector<byte> EncryptString(std::wstring_view const plainText, uint64 const key, uint16 const decryptionOffset, uint32 const bitsPerSymbol)
    {
        uint64 accumulator = 0;
        uint32 bitsInAccumulator = 0;

        std::vector<byte> packedText;
        packedText.reserve((plainText.size() * bitsPerSymbol + 7) / 8);

        for (auto const c : plainText)
        {
            uint32 value = 0;
            if (!c)
                value = 0;
            else if (auto const pos = EncryptionAlphabet.find(c); pos != std::wstring_view::npos)
                value = (uint32)pos + 1;
            else
                value = (uint32)c - decryptionOffset + (uint32)EncryptionAlphabet.size();

            accumulator |= (value & (1ULL << bitsPerSymbol) - 1) << bitsInAccumulator;
            bitsInAccumulator += bitsPerSymbol;

            while (bitsInAccumulator >= 8)
            {
                packedText.push_back((byte)(accumulator & 0xFF));
                accumulator >>= 8;
                bitsInAccumulator -= 8;
            }
        }

        if (bitsInAccumulator > 0)
            packedText.push_back((byte)(accumulator & 0xFF));

        Encryption::RC4(Encryption::RC4::MakeKey(key)).Crypt(packedText);
        return packedText;
    }
    static std::wstring DecryptString(std::span<byte const> const encryptedText, uint64 const key, uint16 const decryptionOffset, uint32 const bitsPerSymbol)
    {
        std::vector packedText(encryptedText.begin(), encryptedText.end());
        Encryption::RC4(Encryption::RC4::MakeKey(key)).Crypt(packedText);

        uint32 accumulator = 0;
        uint32 bitsLeft = 0;
        std::wstring result(8 * packedText.size() / bitsPerSymbol, L'\0');
        for (auto itr = packedText.begin(); auto& c : result)
        {
            for (; bitsLeft <= 24; bitsLeft += 8)
                if (itr != packedText.end())
                    accumulator |= *itr++ << bitsLeft;

            uint32 const value = accumulator & ((1 << bitsPerSymbol) - 1);
            bitsLeft -= bitsPerSymbol;
            accumulator >>= bitsPerSymbol;

            if (!value)
                c = 0;
            else if (value - 1 < EncryptionAlphabet.size())
                c = EncryptionAlphabet[value - 1];
            else
                c = value + decryptionOffset - (uint32)EncryptionAlphabet.size();
        }
        if (auto const trim = result.find_last_not_of(L'\0'); trim != std::wstring::npos && trim + 1 != result.size())
            result.resize(trim + 1);
        return result;
    }
};

}
