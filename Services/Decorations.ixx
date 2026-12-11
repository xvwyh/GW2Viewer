export module GW2Viewer.Services.Decorations;
import GW2Viewer.Common;
import GW2Viewer.Common.Token64;
import GW2Viewer.Content;
import GW2Viewer.Data.Content;
import GW2Viewer.Data.Game;
import GW2Viewer.Utils.Base64;
import GW2Viewer.Utils.Scan;
import std;

namespace GW2Viewer::Services
{

template<typename T>
concept DecorationPayloadType = requires(T& type, uint32 version, std::string_view payload)
{
    { T::Type } -> std::convertible_to<byte>;
    { type.MakePayload(version) } -> std::convertible_to<std::string>;
    { type.ParsePayload(version, payload) } -> std::convertible_to<bool>;
};

export
{

struct Decorations
{
    #pragma pack(push, 1)
    template<typename T, int TypeID>
    struct TypeBase
    {
        static constexpr byte Type = TypeID;

        std::string MakePayload(uint32 version) const
        {
            return std::string((char const*)(T*)this, sizeof(T));
        }
        bool ParsePayload(uint32 version, std::string_view payload)
        {
            if (payload.size() < sizeof(T))
                return false;

            payload.copy((char*)(T*)this, sizeof(T));
            return true;
        }
    };
    template<std::integral UnderlyingType, Content::EContentTypes Type>
    struct ContentObject
    {
        UnderlyingType DataID = 0;

        Data::Content::ContentObject const* GetObject() const { return G::Game.Content.GetByDataID(Type, DataID); }
    };

    struct Text : TypeBase<Text, 1>
    {
        std::string String;

        std::string MakePayload(uint32 version) const
        {
            return String;
        }
        bool ParsePayload(uint32 version, std::string_view payload)
        {
            if (version != 1)
                return false;

            String = payload;
            return true;
        }
    };
    struct ArmorDisplay : TypeBase<ArmorDisplay, 2>
    {
        struct
        {
            union { byte BeardType; byte SylvariGlowIntensity; };
            byte BeardVariant;
            byte BodyVariation;
            byte ChinLength;
            byte EarsType;
            byte EarsVariant;
            byte EyeAngle;
            byte EyebrowAngle;
            byte EyebrowPlacement;
            byte EyebrowThickness;
            byte EyeIrisSize;
            union { byte AsuraFaceSize; byte CharrEyeSquint; byte HumanEyeSizeHeight; byte NornEyeSizeHeight; byte SylvariEyelidShape; };
            byte FaceType;
            byte FaceVariant;
            byte HairColor;
            byte HairColorAccessory;
            byte HairType;
            byte HairVariant;
            union { byte JawWidth; byte CharrEarLength; };
            union { byte LipsFullnessLower; byte CharrTeethSize; };
            union { byte LipsFullnessUpper; byte CharrTiltOfMuzzle; };
            union { byte MouthWidth; byte CharrTiltOfJaw; };
            byte NoseHeight;
            byte NoseHeightBridge;
            union { byte NoseLength; byte AsuraNosePlacement; };
            byte NoseWidth;
            byte NoseWidthBridge;
            byte Race;
            byte Scale;
            byte Sex;
            byte SkinColor;
            byte SkinPattern;
            byte SkinPatternColor;
            byte EyeSize;
            union { byte AsuraCheekPuff; byte CharrEarThickness; byte HumanFemaleCheeks; byte NornFemaleCheeks; byte SylvariFemaleCheeks; };
            union { byte AsuraJawPlacement; byte CharrHeadSize; byte HumanLowerJaw; byte SylvariHeadSize; };
            union { byte AsuraEarLength; byte CharrHornLength; byte HumanHeadSize; byte NornHeadSize; byte SylvariEarLength; };
            union { byte AsuraEarThickness; byte HumanNornHeadWidth; byte SylvariGlowColor; };
            byte AsuraChinShape;
            byte SylvariHeadWidth;
            union { byte AsuraEyeSquint; byte SylvariEyeOpenness; };
            union { byte AsuraEarTipShape; byte SylvariEarTips; };
            union { byte AsuraEyeWidth; byte CharrEyeWidth; byte SylvariEyeWidth; };
            byte AsuraLowerEyelidPlacement;
            byte EyeColor;
        } AppearanceData { };
        struct
        {
            using Element = ContentObject<uint32, Content::SkinDef>;

            Element ArmorChest;
            Element ArmorFeet;
            Element ArmorHands;
            Element ArmorHead;
            Element ArmorLegs;
            Element ArmorShoulders;
            Element Back;
        } Armor;
        struct
        {
            using Element = std::array<ContentObject<uint16, Content::ColorDef>, 4>;

            Element ArmorChest;
            Element ArmorFeet;
            Element ArmorHands;
            Element ArmorHead;
            Element ArmorLegs;
            Element ArmorShoulders;
            Element Back;
        } Colors;
        Token64 AnimationToken;

        static_assert(sizeof(AppearanceData) == 45);

        std::string MakePayload(uint32 version) const
        {
            return std::format("{};{};{};{}",
                Utils::Base64::Encode({ (char const*)&AppearanceData, sizeof(AppearanceData) }),
                Utils::Base64::Encode({ (char const*)&Armor, sizeof(Armor) }),
                Utils::Base64::Encode({ (char const*)&Colors, sizeof(Colors) }),
                AnimationToken.GetString().data());
        }
        bool ParsePayload(uint32 version, std::string_view payload)
        {
            if (version != 1)
                return false;

            try
            {
                auto part = payload.substr(0, payload.find(';'));
                payload = payload.substr(part.size() + 1);
                if (auto const decoded = Utils::Base64::Decode(part); decoded.size() == sizeof(AppearanceData))
                    decoded.copy((char*)&AppearanceData, sizeof(AppearanceData));
                else
                    return false;

                part = payload.substr(0, payload.find(';'));
                payload = payload.substr(part.size() + 1);
                if (auto const decoded = Utils::Base64::Decode(part); decoded.size() == sizeof(Armor))
                    decoded.copy((char*)&Armor, sizeof(Armor));
                else
                    return false;

                part = payload.substr(0, payload.find(';'));
                payload = payload.substr(part.size() + 1);
                if (auto const decoded = Utils::Base64::Decode(part); decoded.size() == sizeof(Colors))
                    decoded.copy((char*)&Colors, sizeof(Colors));
                else
                    return false;

                AnimationToken = payload;
                return true;
            }
            catch (...) { return false; }
        }
    };
    struct WeaponDisplay : TypeBase<WeaponDisplay, 3>
    {
        ContentObject<uint32, Content::SkinDef> SkinDef;

        std::string MakePayload(uint32 version) const
        {
            return std::to_string(SkinDef.DataID);
        }
        bool ParsePayload(uint32 version, std::string_view payload)
        {
            if (version != 1)
                return false;

            return Utils::Scan::Into(payload, SkinDef.DataID);
        }
    };
    #pragma pack(pop)

    using Any = std::variant<
          Text
        , ArmorDisplay
        , WeaponDisplay
    >;

    template<DecorationPayloadType T>
    std::string Make(T const& data, uint32 version = 1)
    {
        return data.MakePayload(version);
    }

    template<DecorationPayloadType T>
    auto Parse(uint32 version, std::string_view payload) const
    {
        std::optional<T> result;

        if (payload.empty())
            return result;

        if (!result.emplace().ParsePayload(version, payload))
            result.reset();
        return result;
    }
    auto Parse(uint32 type, uint32 version, std::string_view payload) const
    {
        std::optional<Any> result;

        if (payload.empty())
            return result;

        auto tryParse = [this, &result, type, version, payload]<typename T>()
        {
            if constexpr (DecorationPayloadType<T>)
                if (type == T::Type)
                    if (!result.emplace().emplace<T>().ParsePayload(version, payload))
                        result.reset();
        };
        [&tryParse]<typename... Types>(std::variant<Types...>*) { (tryParse.operator()<Types>(), ...); }((Any*)nullptr);
        return result;
    }

    #define DEFINE_PARSE(T) auto Parse##T(uint32 version, std::string_view payload) const { return Parse<T>(version, payload); }
    DEFINE_PARSE(Text)
    DEFINE_PARSE(ArmorDisplay)
    DEFINE_PARSE(WeaponDisplay)
    #undef DEFINE_PARSE
};

}

}

export namespace GW2Viewer::G::Services { GW2Viewer::Services::Decorations Decorations; }
