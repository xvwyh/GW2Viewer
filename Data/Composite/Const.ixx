export module GW2Viewer.Data.Composite.Const;
import GW2Viewer.Common;
import std;
import magic_enum;

export namespace GW2Viewer::Data::Composite
{

constexpr uint32 TextureSize = 1024;

enum class ComponentType
{
    BodyChest,
    BodyFeet,
    BodyHands,
    BodyLegs,
    HeadBeard,
    HeadFace,
    HeadHair,
    HeadHorns, // HeadEars
    ItemBoots,
    ItemCoat,
    ItemGloves,
    ItemHelm,
    ItemLeggings,
    ItemMasque,
    ItemShoulders,
};

constinit auto const ComponentSuffix = []
{
    magic_enum::containers::array<ComponentType, char const*> result;
    using enum ComponentType;
    result[BodyChest]     = "bc";
    result[BodyFeet]      = "bf";
    result[BodyHands]     = "bh";
    result[BodyLegs]      = "bl";
    result[HeadBeard]     = "fb";
    result[HeadFace]      = "fa";
    result[HeadHair]      = "ha";
    result[HeadHorns]     = "ea";
    result[ItemBoots]     = "ib";
    result[ItemCoat]      = "ic";
    result[ItemGloves]    = "ig";
    result[ItemHelm]      = "ih";
    result[ItemLeggings]  = "il";
    result[ItemMasque]    = "ih";
    result[ItemShoulders] = "is";
    return result;
}();

constinit std::array<ComponentType, magic_enum::enum_count<ComponentType>()> const ComponentApplyOrder
{ {
    ComponentType::BodyChest,
    ComponentType::BodyFeet,
    ComponentType::BodyHands,
    ComponentType::BodyLegs,
    ComponentType::HeadFace,
    ComponentType::HeadHair,
    ComponentType::HeadHorns,
    ComponentType::HeadBeard,
    ComponentType::ItemBoots,
    ComponentType::ItemCoat,
    ComponentType::ItemGloves,
    ComponentType::ItemHelm,
    ComponentType::ItemShoulders,
    ComponentType::ItemMasque,
    ComponentType::ItemLeggings,
} };

enum class ComponentColorType
{
    ItemBoots,
    ItemCoat,
    ItemGloves,
    ItemHelm,
    ItemLeggings,
    ItemMasque,
    ItemShoulders,
    None,
};
constinit auto const ComponentColorTypeByType = []
{
    magic_enum::containers::array<ComponentType, ComponentColorType> result;
    using enum ComponentType;
    result[BodyChest]     = ComponentColorType::None;
    result[BodyFeet]      = ComponentColorType::None;
    result[BodyHands]     = ComponentColorType::None;
    result[BodyLegs]      = ComponentColorType::None;
    result[HeadBeard]     = ComponentColorType::None;
    result[HeadFace]      = ComponentColorType::None;
    result[HeadHair]      = ComponentColorType::None;
    result[HeadHorns]     = ComponentColorType::None;
    result[ItemBoots]     = ComponentColorType::ItemBoots;
    result[ItemCoat]      = ComponentColorType::ItemCoat;
    result[ItemGloves]    = ComponentColorType::ItemGloves;
    result[ItemHelm]      = ComponentColorType::ItemHelm;
    result[ItemLeggings]  = ComponentColorType::ItemLeggings;
    result[ItemMasque]    = ComponentColorType::ItemMasque;
    result[ItemShoulders] = ComponentColorType::ItemShoulders;
    return result;
}();

enum class HideFlagsBits
{
    ItemCoat,
    ItemLeggings,
    ItemBootsOverlap,
    ItemBoots,
    ItemGloves,
    ItemGlovesOverlap,
    ItemHelm,
    ItemMasque,
    ItemShoulders,
    HeadFace,
    HeadHair,
    BodyChest,
    BodyFeet,
    BodyHands,
    BodyLegs,
    HeadHorns,
    HeadHornsOverlap, // HeadEarsOverlap
    HeadBeard,

    HeadFaceOverlap = HeadHorns,
};
constinit auto const ComponentHideBitByType = []
{
    magic_enum::containers::array<ComponentType, HideFlagsBits> result;
    using enum ComponentType;
    result[BodyChest]     = HideFlagsBits::BodyChest;
    result[BodyFeet]      = HideFlagsBits::BodyFeet;
    result[BodyHands]     = HideFlagsBits::BodyHands;
    result[BodyLegs]      = HideFlagsBits::BodyLegs;
    result[HeadBeard]     = HideFlagsBits::HeadBeard;
    result[HeadFace]      = HideFlagsBits::HeadFace;
    result[HeadHair]      = HideFlagsBits::HeadHair;
    result[HeadHorns]     = HideFlagsBits::HeadHorns;
    result[ItemBoots]     = HideFlagsBits::ItemBoots;
    result[ItemCoat]      = HideFlagsBits::ItemCoat;
    result[ItemGloves]    = HideFlagsBits::ItemGloves;
    result[ItemHelm]      = HideFlagsBits::ItemHelm;
    result[ItemLeggings]  = HideFlagsBits::ItemLeggings;
    result[ItemMasque]    = HideFlagsBits::ItemMasque;
    result[ItemShoulders] = HideFlagsBits::ItemShoulders;
    return result;
}();

auto ComponentHideFlagsCombine(magic_enum::containers::array<ComponentType, std::bitset<32>> hideFlags)
{
    using enum ComponentType;
    std::bitset<32> combined;
    for (auto const type : { ItemCoat, ItemLeggings, ItemBoots, ItemGloves, ItemHelm, ItemShoulders, ItemMasque, HeadFace, HeadHair, HeadHorns, HeadBeard, BodyChest, BodyFeet, BodyHands, BodyLegs })
        if (!combined.test(std::to_underlying(ComponentHideBitByType[type])))
            combined |= hideFlags[type];
    return combined;
}

void ComponentShouldShow(ComponentType type, std::bitset<32> hideFlags, bool* showMesh, bool* showOverlap)
{
    if (showMesh)
        *showMesh = !hideFlags.test(std::to_underlying(ComponentHideBitByType[type]));

    if (showOverlap)
    {
        std::optional<HideFlagsBits> bit;
        switch (type)
        {
            using enum ComponentType;
            case HeadFace: bit = HideFlagsBits::HeadFaceOverlap; break;
            case HeadHair: bit = HideFlagsBits::HeadHornsOverlap; break;
            case ItemBoots: bit = HideFlagsBits::ItemBootsOverlap; break;
            case ItemGloves: bit = HideFlagsBits::ItemGlovesOverlap; break;
        }
        *showOverlap = !bit || !hideFlags.test(std::to_underlying(*bit));
    }
}

}

template<>
struct magic_enum::customize::enum_range<GW2Viewer::Data::Composite::ComponentColorType>
{
    constexpr static int max = std::to_underlying(GW2Viewer::Data::Composite::ComponentColorType::ItemShoulders);
};
static_assert(magic_enum::enum_count<GW2Viewer::Data::Composite::ComponentColorType>() == std::to_underlying(GW2Viewer::Data::Composite::ComponentColorType::None));
