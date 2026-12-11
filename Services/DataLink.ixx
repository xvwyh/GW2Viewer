export module GW2Viewer.Services.DataLink;
import GW2Viewer.Common;
import GW2Viewer.Common.GUID;
import GW2Viewer.Content;
import GW2Viewer.Data.Content;
import GW2Viewer.Data.Game;
import GW2Viewer.Utils.Base64;
import std;

namespace GW2Viewer::Services
{

template<typename T>
concept DataLinkType = requires(T& type, std::string_view payload)
{
    { T::Type } -> std::convertible_to<byte>;
    { type.MakePayload() } -> std::convertible_to<std::string>;
    { type.ParsePayload(payload) } -> std::convertible_to<bool>;
};

export
{

struct DataLink
{
    #pragma pack(push, 1)
    template<typename T, int TypeID>
    struct TypeBase
    {
        static constexpr byte Type = TypeID;

        std::string MakePayload() const
        {
            return std::string((char const*)(T*)this, sizeof(T));
        }
        bool ParsePayload(std::string_view payload)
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

    struct Achievement : TypeBase<Achievement, 14>
    {
        ContentObject<uint16, Content::AchievementDef> AchievementDef;
    };
    struct Build : TypeBase<Build, 13> { };
    struct ChatChannel : TypeBase<ChatChannel, 0>
    {
        byte EChatChannel = 0;
    };
    struct Coin : TypeBase<Coin, 1>
    {
        uint32 Quantity = 0;
    };
    struct CraftingRecipe : TypeBase<CraftingRecipe, 9>
    {
        ContentObject<uint32, Content::CraftingRecipeDef> CraftingRecipeDef;
    };
    struct FashionGear : TypeBase<FashionGear, 15>
    {
        template<Content::EContentTypes T> struct Element : ContentObject<uint16, T> { };
        template<Content::EContentTypes T> struct ElementWithColor : Element<T> { std::array<Element<Content::ColorDef>, 4> Colors { }; };

        Element<Content::SkinDef> AquaticHead;
        ElementWithColor<Content::SkinDef> ArmorBack;
        ElementWithColor<Content::SkinDef> ArmorChest;
        ElementWithColor<Content::SkinDef> ArmorFeet;
        ElementWithColor<Content::SkinDef> ArmorHands;
        ElementWithColor<Content::SkinDef> ArmorHead;
        ElementWithColor<Content::SkinDef> ArmorLegs;
        ElementWithColor<Content::SkinDef> ArmorShoulders;
        ElementWithColor<Content::OutfitDef> Outfit;
        Element<Content::SkinDef> WeaponAquaticA;
        Element<Content::SkinDef> WeaponAquaticB;
        Element<Content::SkinDef> WeaponTerrestrialAPrimary;
        Element<Content::SkinDef> WeaponTerrestrialASecondary;
        Element<Content::SkinDef> WeaponTerrestrialBPrimary;
        Element<Content::SkinDef> WeaponTerrestrialBSecondary;
        struct
        {
            uint16 AquaticHead : 1;
            uint16 ArmorBack : 1;
            uint16 ArmorChest : 1;
            uint16 ArmorFeet : 1;
            uint16 ArmorHands : 1;
            uint16 ArmorHead : 1;
            uint16 ArmorLegs : 1;
            uint16 ArmorShoulders : 1;
            uint16 Outfit : 1;
            uint16 WeaponAquaticA : 1;
            uint16 WeaponAquaticB : 1;
            uint16 WeaponTerrestrialAPrimary : 1;
            uint16 WeaponTerrestrialASecondary : 1;
            uint16 WeaponTerrestrialBPrimary : 1;
            uint16 WeaponTerrestrialBSecondary : 1;
        } Visible { };
    };
    struct FashionTravel : TypeBase<FashionTravel, 16>
    {
        template<Content::EContentTypes T> struct Element : ContentObject<uint16, T> { };
        template<Content::EContentTypes T> struct ElementWithColor : Element<T> { std::array<Element<Content::ColorDef>, 4> Colors { }; };

        ElementWithColor<Content::GliderSkinDef> Glider;
        ElementWithColor<Content::MagicDoorSkinDef> MagicDoor;
        ElementWithColor<Content::MountSkinDef> Jackal;
        ElementWithColor<Content::MountSkinDef> Griffon;
        ElementWithColor<Content::MountSkinDef> Springer;
        ElementWithColor<Content::MountSkinDef> Skimmer;
        ElementWithColor<Content::MountSkinDef> Raptor;
        ElementWithColor<Content::MountSkinDef> Rollerbeetle;
        ElementWithColor<Content::MountSkinDef> WvW;
        ElementWithColor<Content::MountSkinDef> Dragon;
        ElementWithColor<Content::MountSkinDef> Boat;
        ElementWithColor<Content::MountSkinDef> Turtle;
        uint16 Terminator = 0x0FFF;

        bool ParsePayload(std::string_view payload)
        {
            if (!TypeBase::ParsePayload(payload))
                return false;

            return Terminator == 0x0FFF;
        }
    };
    struct Item : TypeBase<Item, 2>
    {
        template<Content::EContentTypes T> struct Element : ContentObject<uint32, T> { };

        byte Quantity = 1;
        Element<Content::ItemDef> ItemDef;
        Element<Content::SkinDef> SkinDef;
        std::array<Element<Content::ItemDef>, 2> Upgrades;
        uint64 KeyName = 0;
        uint64 KeyDescription = 0;

        enum : uint32
        {
            HAS_SKIN            = 0x80000000,
            HAS_UPGRADE_1       = 0x40000000,
            HAS_UPGRADE_2       = 0x20000000,
            HAS_KEY_NAME        = 0x10000000,
            HAS_KEY_DESCRIPTION = 0x08000000,
            ID_MASK             = 0x07FFFFFF,
        };

        std::string MakePayload() const
        {
            struct
            {
                byte Quantity;
                uint32 ID;
                byte Data[4 + 4 + 4 + 8 + 8];
            } packed { Quantity, ItemDef.DataID };
            static_assert(sizeof(packed) == 5 + 28);

            byte* data = packed.Data;
            if (SkinDef.DataID)
            {
                packed.ID |= HAS_SKIN;
                *((uint32*&)data)++ = SkinDef.DataID;
            }
            if (Upgrades[0].DataID)
            {
                packed.ID |= HAS_UPGRADE_1;
                *((uint32*&)data)++ = Upgrades[0].DataID;
            }
            if (Upgrades[1].DataID)
            {
                packed.ID |= HAS_UPGRADE_2;
                *((uint32*&)data)++ = Upgrades[1].DataID;
            }
            if (Data::Content::ContentObject const* itemDef = ItemDef.GetObject())
            {
                if (auto const key = G::Game.Encryption.GetTextKey((*itemDef)["TextName"]); key && *key)
                {
                    packed.ID |= HAS_KEY_NAME;
                    *((uint64*&)data)++ = *key;
                }
                if (auto const key = G::Game.Encryption.GetTextKey((*itemDef)["TextDescription"]); key && *key)
                {
                    packed.ID |= HAS_KEY_DESCRIPTION;
                    *((uint64*&)data)++ = *key;
                }
            }

            return std::string((char const*)&packed, (char const*)data);
        }
        bool ParsePayload(std::string_view payload)
        {
            struct
            {
                byte Quantity;
                uint32 ID;
                byte Data[4 + 4 + 4 + 8 + 8];
            } packed { };
            static_assert(sizeof(packed) == 5 + 28);

            if (payload.size() > sizeof(packed))
                return false;

            payload.copy((char*)&packed, 0);

            Quantity = packed.Quantity;
            ItemDef.DataID = packed.ID & ID_MASK;

            byte const* data = packed.Data;
            if (packed.ID & HAS_SKIN)
                SkinDef.DataID = *((uint32 const*&)data)++;
            if (packed.ID & HAS_UPGRADE_1)
                Upgrades[0].DataID = *((uint32 const*&)data)++;
            if (packed.ID & HAS_UPGRADE_2)
                Upgrades[1].DataID = *((uint32 const*&)data)++;
            if (packed.ID & HAS_KEY_NAME)
                KeyName = *((uint64 const*&)data)++;
            if (packed.ID & HAS_KEY_DESCRIPTION)
                KeyDescription = *((uint64 const*&)data)++;

            return true;
        }
    };
    struct NpcText : TypeBase<NpcText, 3>
    {
        uint32 StringID = 0;

        auto GetText() const { return G::Game.Text.Get(StringID); }
    };
    struct Outfit : TypeBase<Outfit, 11>
    {
        ContentObject<uint32, Content::OutfitDef> OutfitDef;
    };
    struct PointOfInterest : TypeBase<PointOfInterest, 4>
    {
        ContentObject<uint32, Content::PointOfInterestDef> PointOfInterestDef;
    };
    struct PvpGame : TypeBase<PvpGame, 5>
    {
        union
        {
            GUID PvpGameID = { };
            GUID ActivityDefGUID;
        };

        Data::Content::ContentObject const* GetActivityDef() const { return G::Game.Content.GetByGUID(ActivityDefGUID); }
    };
    struct Skill : TypeBase<Skill, 6>
    {
        ContentObject<uint32, Content::SkillDef> SkillDef;
    };
    struct Skin : TypeBase<Skin, 10>
    {
        ContentObject<uint32, Content::SkinDef> SkinDef;
    };
    struct Trait : TypeBase<Trait, 7>
    {
        ContentObject<uint32, Content::TraitDef> TraitDef;
    };
    struct User : TypeBase<User, 8>
    {
        GUID UserID;
    };
    struct WvwObjective : TypeBase<WvwObjective, 12>
    {
        ContentObject<uint32, Content::WvwObjectiveDef> WvwObjectiveDef;
        ContentObject<uint32, Content::MapDef> MapDef;
    };
    #pragma pack(pop)

    using Any = std::variant<
          Achievement
        , Build
        , Coin
        , CraftingRecipe
        , FashionGear
        , FashionTravel
        , Item
        , NpcText
        , Outfit
        , PointOfInterest
        , PvpGame
        , Skill
        , Skin
        , Trait
        , User
        , WvwObjective
    >;

    template<DataLinkType T>
    std::string Make(T const& data)
    {
        auto payload = data.MakePayload();
        payload.insert(0, 1, T::Type);
        return Decorate(Utils::Base64::Encode(payload));
    }

    template<DataLinkType T>
    auto Parse(std::string_view dataLink) const
    {
        std::optional<T> result;

        std::string payload;
        try { payload = Utils::Base64::Decode(Undecorate(dataLink)); } catch (...) { }
        if (payload.empty() || payload.front() != T::Type)
            return result;

        if (!result.emplace().ParsePayload(payload.substr(1)))
            result.reset();
        return result;
    }
    auto Parse(std::string_view dataLink) const
    {
        std::optional<Any> result;

        std::string payload;
        try { payload = Utils::Base64::Decode(Undecorate(dataLink)); } catch (...) { }
        if (payload.empty())
            return result;

        auto tryParse = [this, &result, payload]<typename T>()
        {
            if constexpr (DataLinkType<T>)
                if (payload.front() == T::Type)
                    if (!result.emplace().emplace<T>().ParsePayload(payload.substr(1)))
                        result.reset();
        };
        [&tryParse]<typename... Types>(std::variant<Types...>*) { (tryParse.operator()<Types>(), ...); }((Any*)nullptr);
        return result;
    }

    #define DEFINE_PARSE(T) auto Parse##T(std::string_view dataLink) const { return Parse<T>(dataLink); }
    DEFINE_PARSE(Achievement)
    DEFINE_PARSE(Build)
    DEFINE_PARSE(Coin)
    DEFINE_PARSE(CraftingRecipe)
    DEFINE_PARSE(FashionGear)
    DEFINE_PARSE(FashionTravel)
    DEFINE_PARSE(Item)
    DEFINE_PARSE(NpcText)
    DEFINE_PARSE(Outfit)
    DEFINE_PARSE(PointOfInterest)
    DEFINE_PARSE(PvpGame)
    DEFINE_PARSE(Skill)
    DEFINE_PARSE(Skin)
    DEFINE_PARSE(Trait)
    DEFINE_PARSE(User)
    DEFINE_PARSE(WvwObjective)
    #undef DEFINE_PARSE

private:
    static std::string Decorate(std::string_view payload)
    {
        if (payload.starts_with("[&") && payload.ends_with("]"))
            return std::string(payload);

        return std::format("[&{}]", payload);
    }
    static std::string_view Undecorate(std::string_view dataLink)
    {
        auto const start = dataLink.find_first_not_of(" [&");
        auto const end = dataLink.find_last_not_of("] ");
        if (start == std::string_view::npos)
            return { };

        dataLink = dataLink.substr(start, end - start + 1);
        if (!std::ranges::all_of(dataLink, [](char c) { return c >= 'A' && c <= 'Z' || c >= 'a' && c <= 'z' || c >= '0' && c <= '9' || c == '+' || c == '/' || c == '='; }))
            return { };

        return dataLink;
    }
};

}

}

export namespace GW2Viewer::G::Services { GW2Viewer::Services::DataLink DataLink; }
