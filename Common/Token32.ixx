module;
#include "Utils/Scan.h"

export module GW2Viewer.Common.Token32;
import GW2Viewer.Common;
import GW2Viewer.Common.JSON;
import GW2Viewer.Utils.ConstString;
import std;
import <cctype>;
import <boost/container/small_vector.hpp>;
#include "Macros.h"

export namespace GW2Viewer { class Token32; }
template<> struct std::hash<GW2Viewer::Token32>;

class GW2Viewer::Token32
{
    static constexpr std::string_view alphabet = "abcdefghiklmnopvrstuwxy";
    uint32 m_data;

public:
    Token32() : m_data(0) { }
    Token32(uint32 data) : m_data(data) { }
    Token32(std::string_view string) : Token32(FromString(string)) { }
    Token32(char const* string) : Token32(std::string_view(string)) { }
    Token32(Token32 const&) = default;
    Token32(Token32&&) = default;
    Token32& operator=(Token32 const&) = default;
    Token32& operator=(Token32&&) = default;

    [[nodiscard]] auto GetSingleString() const
    {
        boost::container::small_vector<char, 8> decoded;
        if (uint32 token = m_data; token >= 0x30000000)
        {
            if (token -= 0x30000000)
            {
                while (token)
                {
                    decoded.emplace_back(alphabet[token % 23]);
                    token /= 23;
                }
            }
        }
        decoded.emplace_back('\0');
        return decoded;
    }
    [[nodiscard]] auto GetString() const
    {
        boost::container::small_vector<char, 8 * 128> decoded;
        if (uint32 token = m_data; token >= 0x30000000)
        {
            if (token -= 0x30000000)
            {
                while (token)
                {
                    decoded.emplace_back(alphabet[token % 23]);
                    token /= 23;
                }
            }
        }
        decoded.emplace_back('\0');

        uint32 strLen = decoded.size();
        for (uint32 i = 0; i < strLen; ++i)
        {
            char alt = 0;
            switch (decoded[i])
            {
                case 'k': alt = 'j'; break;
                case 'v': alt = 'q'; break;
                case 'x': alt = 'z'; break;
            }
            if (alt)
            {
                uint32 dataLen = decoded.size();
                decoded.resize(dataLen + dataLen);
                std::copy_n(decoded.data(), dataLen, decoded.data() + dataLen);
                decoded[dataLen - 1] = '/';
                for (uint32 j = dataLen + i; j < dataLen * 2; j += strLen)
                    decoded[j] = alt;
            }
        }

        return decoded;
    }
    [[nodiscard]] static uint32 FromString(std::string_view string)
    {
        uint32 token = 0;
        uint32 factor = 1;

        for (char c : string)
        {
            c = tolower(c);
            switch (c)
            {
                case 'j': c = 'k'; break;
                case 'q': c = 'v'; break;
                case 'z': c = 'x'; break;
            }
            if (auto const pos = alphabet.find(c); pos != std::string_view::npos)
                token += pos * factor;
            else
                return 0;

            factor *= 23;
        }

        return token + 0x30000000;
    }

    operator bool() const { return m_data; }
    bool operator==(Token32 const&) const = default;
    auto operator<=>(Token32 const&) const = default;
    friend struct std::hash<Token32>;
};

template<class CharT>
struct std::formatter<GW2Viewer::Token32, CharT>
{
    constexpr auto parse(auto& ctx) { return ctx.begin(); }
    auto format(GW2Viewer::Token32 const& token, auto& ctx) const
    {
        return std::format_to(ctx.out(), "{}", token.GetString().data());
    }
};

template<>
struct scn::scanner<GW2Viewer::Token32> : empty_parser
{
    template<typename Context>
    error scan(GW2Viewer::Token32& token, Context& ctx)
    {
        std::basic_string<typename Context::char_type> str;
        static constexpr GW2Viewer::ConstString format = "{}";
        auto result = scan_usertype(ctx, format.get<typename Context::char_type>(), str);
        token = str.c_str();
        return result;
    }
};

template<>
struct std::hash<GW2Viewer::Token32>
{
    std::size_t operator()(GW2Viewer::Token32 const& token) const noexcept
    {
        return std::hash<decltype(token.m_data)>()(token.m_data);
    }
};

SERIALIZE_AS_STRING(GW2Viewer::Token32)
