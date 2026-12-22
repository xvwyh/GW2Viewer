module;
#include "Utils/Scan.h"

export module GW2Viewer.Common.Token64;
import GW2Viewer.Common;
import GW2Viewer.Common.JSON;
import GW2Viewer.Utils.ConstString;
import std;
import <cctype>;
import <boost/container/small_vector.hpp>;
#include "Macros.h"

export namespace GW2Viewer { class Token64; }
template<> struct std::hash<GW2Viewer::Token64>;

class GW2Viewer::Token64
{
    uint64 m_data;

public:
    Token64() : m_data(0) { }
    Token64(uint64 data) : m_data(data) { }
    Token64(std::string_view string) : Token64(FromString(string)) { }
    Token64(char const* string) : Token64(std::string_view(string)) { }
    Token64(Token64 const&) = default;
    Token64(Token64&&) = default;
    Token64& operator=(Token64 const&) = default;
    Token64& operator=(Token64&&) = default;

    [[nodiscard]] byte GetNumber() const { return m_data >> 60; }
    [[nodiscard]] Token64 GetTokenWithoutNumber() const { return m_data & 0xFFFFFFFFFFFFFFF; }

    [[nodiscard]] auto GetString() const
    {
        boost::container::small_vector<char, 16> decoded;
        if (uint64 token = m_data)
        {
            uint64 const tokenNum = token >> 60;
            for (token &= 0xFFFFFFFFFFFFFFF; token; token >>= 5)
                decoded.emplace_back(token & 0x1F ? '`' + (token & 0x1F) : ' ');
            if (tokenNum)
            {
                decoded.emplace_back('0' + tokenNum / 10);
                decoded.emplace_back('0' + tokenNum % 10);
            }
        }
        decoded.emplace_back('\0');
        return decoded;
    }
    [[nodiscard]] static uint64 FromString(std::string_view string)
    {
        uint64 token = 0;
        int len = string.size();

        uint64 tokenNum = 0;
        if (len >= 2 && isdigit(string[len - 2]) && isdigit(string[len - 1]))
        {
            tokenNum = (string[len - 2] - '0') * 10 + (string[len - 1] - '0');
            len -= 2;
        }

        for (int i = std::min(11, len - 1); i >= 0; --i)
        {
            token <<= 5;
            if (auto const c = string[i]; c >= 'A' && c <= 'Z')
                token |= c - 'A' + 1;
            else if (c >= 'a' && c <= 'z')
                token |= c - 'a' + 1;
        }

        token |= tokenNum << 60;

        return token;
    }

    operator bool() const { return m_data; }
    bool operator==(Token64 const&) const = default;
    auto operator<=>(Token64 const&) const = default;
    friend struct std::hash<Token64>;
};

template<class CharT>
struct std::formatter<GW2Viewer::Token64, CharT>
{
    constexpr auto parse(auto& ctx) { return ctx.begin(); }
    auto format(GW2Viewer::Token64 const& token, auto& ctx) const
    {
        return std::format_to(ctx.out(), "{}", token.GetString().data());
    }
};

template<>
struct scn::scanner<GW2Viewer::Token64> : empty_parser
{
    template<typename Context>
    error scan(GW2Viewer::Token64& token, Context& ctx)
    {
        std::basic_string<typename Context::char_type> str;
        static constexpr GW2Viewer::ConstString format = "{}";
        auto result = scan_usertype(ctx, format.get<typename Context::char_type>(), str);
        token = str.c_str();
        return result;
    }
};

template<>
struct std::hash<GW2Viewer::Token64>
{
    std::size_t operator()(GW2Viewer::Token64 const& token) const noexcept
    {
        return std::hash<decltype(token.m_data)>()(token.m_data);
    }
};

SERIALIZE_AS_STRING(GW2Viewer::Token64)
