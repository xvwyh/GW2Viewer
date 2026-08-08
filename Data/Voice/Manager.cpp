module GW2Viewer.Data.Voice.Manager;
import GW2Viewer.Common.FourCC;
import GW2Viewer.Data.Encryption.Asset;
import GW2Viewer.Data.Encryption.RC4;
import GW2Viewer.Data.Game;
import GW2Viewer.User.Config;
import magic_enum;

namespace GW2Viewer::Data::Voice
{

void Manager::Load(Utils::Async::ProgressBarContext& progress)
{
    progress.Start("Loading sound bank index");
    if (auto const file = G::Game.Archive.GetPackFile(184774))
    {
        if (uint32 const bankIndexFileID = file->QueryChunk(fcc::AMSP)["audioSettings"]["bankIndexFileName"])
        {
            if (auto const bankIndex = G::Game.Archive.GetPackFile(bankIndexFileID))
            {
                for (auto const& language : bankIndex->QueryChunk(fcc::BIDX)["bankLanguage"])
                {
                    std::ranges::transform(language["bankFileName"], std::back_inserter(m_files[(Language)language.GetArrayIndex()]), [](auto const& filename) { return G::Game.Archive.GetFileEntry(filename["fileName"]); });
                    if (auto const maxID = m_voicesPerFile * language["bankFileName[]"].GetArraySize(); m_maxID < maxID)
                        m_maxID = maxID;
                }
            }
        }
    }
}

bool Manager::WipeCache(uint32 voiceID)
{
    if (voiceID >= m_maxID)
        return false;

    std::scoped_lock _(m_lock);

    bool result = false;
    for (auto& cache : m_statusCache | std::views::values)
        result |= cache.erase(voiceID);

    return result;
}

Encryption::Status Manager::GetStatus(uint32 voiceID) { return GetStatus(voiceID, G::Config.Language); }
Encryption::Status Manager::GetStatus(uint32 voiceID, Language lang)
{
    if (voiceID >= m_maxID)
        return Encryption::Status::Missing;

    std::scoped_lock _(m_lock);

    auto result = Encryption::Status::Missing;
    for (uint32 checkLangIndex = 0; checkLangIndex < magic_enum::enum_count<Language>(); ++checkLangIndex)
    {
        // Effectively swap currently selected language and english, checking the current language first, and then english instead of the current language when iteration arrives at it
        Language checkLang = checkLangIndex ? (Language)checkLangIndex : lang;
        if (checkLangIndex && checkLang == lang)
            checkLang = { };

        auto& cache = m_statusCache[checkLang];
        auto itr = cache.find(voiceID);
        if (itr == cache.end())
        {
            itr = cache.emplace(voiceID, [=]
            {
                auto const data = Get(voiceID, checkLang);
                if (data.empty())
                    return Encryption::Status::Missing;

                auto test = [](std::span<byte const> data)
                {
                    if (data.size() >= 2 && data[0] == 0xFF && data[1] == 0xFB)
                        return true;
                    if (data.size() >= 4 && *(fcc const*)data.data() == fcc::OggS)
                        return true;
                    return false;
                };

                if (test(data))
                    return Encryption::Status::Unencrypted;

                if (auto const decryptionKey = G::Game.Encryption.GetAssetKey(Encryption::AssetType::Voice, voiceID))
                {
                    std::vector encrypted { std::from_range, data };
                    Encryption::RC4(Encryption::RC4::MakeKey(*decryptionKey)).Crypt(encrypted);

                    if (test(encrypted))
                        return Encryption::Status::Decrypted;
                }

                return Encryption::Status::Encrypted;
            }()).first;
        }

        result = itr->second;
        if (result == Encryption::Status::Missing)
        {
            switch (G::Config.UI.TextVariantVoiceDecryptionStatusMissingStrategy)
            {
                using enum User::Config::UI::TextVariantVoiceDecryptionStatusMissingStrategies;
                case Missing:
                    return result;
                case KeyAvailability:
                    if (auto const decryptionKey = G::Game.Encryption.GetAssetKey(Encryption::AssetType::Voice, voiceID))
                        return *decryptionKey ? Encryption::Status::Decrypted : Encryption::Status::Unencrypted;
                    return Encryption::Status::Encrypted;
                case AllLanguages:
                    continue;
            }
        }

        return result;
    }

    return result;
}

std::span<byte const> Manager::Get(uint32 voiceID) { return Get(voiceID, G::Config.Language); }
std::span<byte const> Manager::Get(uint32 voiceID, Language lang)
{
    if (voiceID >= m_maxID)
        return { };

    std::scoped_lock _(m_lock);

    uint32 const fileIndex = voiceID / m_voicesPerFile;
    uint32 const voiceIndex = voiceID % m_voicesPerFile;
    auto& files = m_packFiles[lang];
    if (files.empty())
    {
        if (auto const count = m_files[lang].size())
            files.resize(count);
        else
            return { };
    }

    auto& file = files[fileIndex];
    if (!file)
    {
        auto const archiveFile = m_files[lang][fileIndex];
        if (!archiveFile)
            return { };
        file = archiveFile->GetPackFile();
        if (!file)
            return { };
    }

    if (auto const field = file->QueryChunk(fcc::BKCK)["asndFile"][voiceIndex]["audioData[]"])
        if (auto const audioData = Pack::PackFile({ field.GetPointer(), field.GetArraySize() }).QueryChunk(fcc::ASND)["audioData[]"])
            return { audioData.GetPointer(), audioData.GetArraySize() };

    return { };
}

}
