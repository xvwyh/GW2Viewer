module GW2Viewer.Data.Composite.Composite;
import GW2Viewer.Common.Time;
import GW2Viewer.Content;
import GW2Viewer.Data.Game;
import GW2Viewer.Utils.Thread;
import <gsl/util>;
#include "Macros.h"

namespace GW2Viewer::Data::Composite
{

void Composite::Texture::Blit(Rect const& rect, ImVec2i sourceOffset, Data::Texture::TextureEntry const& texture)
{
    auto const source = std::mdspan((Pixel const*)texture.Data.data(), texture.Height, texture.Width);
    auto const dest = std::mdspan(Data.data(), Size.y, Size.x);
    for (uint32 y = rect.Min.y; y < rect.Max.y; ++y)
        for (uint32 x = rect.Min.x; x < rect.Max.x; ++x)
            dest[y, x] = source[y - sourceOffset.y, x - sourceOffset.x];
}
void Composite::Texture::Blit(BlitOverlap const& overlap, ImVec2i sourceOffset, Data::Texture::TextureEntry const& texture)
{
    for (auto const& rect : overlap.Rects)
        Blit(rect, sourceOffset, texture);
}
void Composite::Texture::Blit(BlitOverlap const& overlap, Data::Texture::TextureEntry const& texture)
{
    if (overlap.Rects.empty())
        return;

    Blit(overlap, overlap.GetMin(Size), texture);
}

void Composite::Texture::ColorShift(Rect const& rect, ImVec2i sourceOffset, Data::Texture::TextureEntry const& texture, Color const& colorShift, Data::Texture::TextureEntry const* maskData)
{
    auto const source = std::mdspan((Pixel const*)texture.Data.data(), texture.Height, texture.Width);
    auto const mask = std::mdspan((Pixel const*)(maskData ? maskData->Data.data() : nullptr), maskData ? maskData->Height : 1, maskData ? maskData->Width : 1);
    auto const dest = std::mdspan(Data.data(), Size.y, Size.x);
    for (uint32 y = rect.Min.y; y < rect.Max.y; ++y)
        for (uint32 x = rect.Min.x; x < rect.Max.x; ++x)
            dest[y, x].ColorShift(source[y - sourceOffset.y, x - sourceOffset.x], colorShift, maskData ? mask[y - sourceOffset.y, x - sourceOffset.x].R : 0xFF);
}
void Composite::Texture::ColorShift(BlitOverlap const& overlap, ImVec2i sourceOffset, Data::Texture::TextureEntry const& texture, Color const& colorShift, Data::Texture::TextureEntry const* maskData)
{
    for (auto const& rect : overlap.Rects)
        ColorShift(rect, sourceOffset, texture, colorShift, maskData);
}
void Composite::Texture::ColorShift(BlitOverlap const& overlap, Data::Texture::TextureEntry const& texture, Color const& colorShift, Data::Texture::TextureEntry const* maskData)
{
    ColorShift(overlap, overlap.GetMin(Size), texture, colorShift, maskData);
}

void Composite::Texture::Cut(Rect const& rect, ImVec2i sourceOffset, Data::Texture::TextureEntry const& texture, Data::Texture::TextureEntry const& maskData)
{
    auto const source = std::mdspan((Pixel const*)texture.Data.data(), texture.Height, texture.Width);
    auto const mask = std::mdspan((Pixel const*)maskData.Data.data(), maskData.Height, maskData.Width);
    auto const dest = std::mdspan(Data.data(), Size.y, Size.x);
    for (uint32 y = rect.Min.y; y < rect.Max.y; ++y)
        for (uint32 x = rect.Min.x; x < rect.Max.x; ++x)
            dest[y, x].Cut(source[y - sourceOffset.y, x - sourceOffset.x], mask[y - sourceOffset.y, x - sourceOffset.x].R);
}
void Composite::Texture::Cut(BlitOverlap const& overlap, ImVec2i sourceOffset, Data::Texture::TextureEntry const& texture, Data::Texture::TextureEntry const& maskData)
{
    for (auto const& rect : overlap.Rects)
        Cut(rect, sourceOffset, texture, maskData);
}
void Composite::Texture::Cut(BlitOverlap const& overlap, Data::Texture::TextureEntry const& texture, Data::Texture::TextureEntry const& maskData)
{
    Cut(overlap, overlap.GetMin(Size), texture, maskData);
}

void Composite::Texture::Composite(BlitOverlap const& overlap, ImVec2i sourceOffset, Data::Texture::TextureEntry const& texture, CompositePass const& pass)
{
    bool passIsActiveButMaskless = pass.Flags & 0x40;
    if (pass.ColorShift)
    {
        if (pass.MaskData || passIsActiveButMaskless)
            ColorShift(overlap, sourceOffset, texture, *pass.ColorShift, pass.MaskData);
    }
    else if (pass.MaskData)
        Cut(overlap, sourceOffset, texture, *pass.MaskData);
    //else if (passIsActiveButMaskless)
    //    Blit(overlap, sourceOffset, texture);
}
void Composite::Texture::Composite(BlitOverlap const& overlap, ImVec2i sourceOffset, Data::Texture::TextureEntry const& texture, std::span<CompositePass const> passes, Utils::Async::Context context)
{
    for (auto const& pass : passes)
    {
        CHECK_ASYNC;
        Composite(overlap, sourceOffset, texture, pass);
    }
}
void Composite::Texture::Composite(BlitOverlap const& overlap, Data::Texture::TextureEntry const& texture, std::span<CompositePass const> passes, Utils::Async::Context context)
{
    Composite(overlap, overlap.GetMin(Size), texture, passes, context);
}

void Composite::Texture::CreateDeviceTexture()
{
    DeviceTexture = G::Game.Texture.Create(Size.x, Size.y, Data.data());
}

Composite::ComponentColor::ComponentColor(uint32 colorDefDataID, uint32 materialType) : ColorDefDataID(colorDefDataID)
{
    if (auto const colorDef = G::Game.Content.GetByDataID(GW2Viewer::Content::ColorDef, colorDefDataID))
        Color = { *colorDef, materialType };
}
Composite::ComponentColor::ComponentColor(Content::ContentObject const& colorDef, uint32 materialType) : ColorDefDataID(*colorDef.GetDataID()), Color(colorDef, materialType) { }

bool Composite::SetRaceToken(Token64 raceToken)
{
    if (m_data.RaceToken == raceToken)
        return false;

    m_data =
    {
        .RaceToken = raceToken,
        .RaceData = G::Game.Composite.GetRaceSexData(raceToken),
    };
    return true;
}
bool Composite::SetRaceSex(Race race, Sex sex)
{
    return SetRaceToken({ std::format("{}{}", race, sex) });
}

uint32 Composite::GetSkinStyleCount() const { return GetRaceData()["skinStyles[]"].GetArraySize(); }
bool Composite::SetSkinStyle(uint32 index)
{
    if (m_data.SkinStyle == index || index >= GetSkinStyleCount())
        return false;

    m_data.SkinStyle = index;
    return true;
}

uint32 Composite::GetSkinPatternCount() const { return GetRaceData()["skinPatterns[]"].GetArraySize(); }
bool Composite::SetSkinPattern(uint32 index)
{
    if (m_data.SkinPattern == index || index > GetSkinPatternCount())
        return false;

    m_data.SkinPattern = index;
    return true;
}

bool Composite::AddSkinComponents()
{
    ClearComponent(ComponentType::BodyChest);
    ClearComponent(ComponentType::BodyFeet);
    ClearComponent(ComponentType::BodyHands);
    ClearComponent(ComponentType::BodyLegs);
    if (auto const skinStyle = GetRaceData()["skinStyles"][m_data.SkinStyle])
    {
        AddComponent(skinStyle["chest"]);
        AddComponent(skinStyle["feet"]);
        AddComponent(skinStyle["hands"]);
        AddComponent(skinStyle["legs"]);
        return true;
    }
    auto result = true;
    result &= AddComponent(Token64(std::format("skinbc{:02}", m_data.SkinStyle)));
    result &= AddComponent(Token64(std::format("skinbf{:02}", m_data.SkinStyle)));
    result &= AddComponent(Token64(std::format("skinbh{:02}", m_data.SkinStyle)));
    result &= AddComponent(Token64(std::format("skinbl{:02}", m_data.SkinStyle)));
    return result;
}

Composite::Component const* Composite::GetComponent(Token64 compositeToken) const
{
    for (auto& component : m_data.Components)
        if (component.CompositeToken == compositeToken)
            return &component;

    return nullptr;
}
bool Composite::AddComponent(Token64 compositeToken)
{
    auto const fileData = GetRaceData().GetFileData(compositeToken);
    if (!fileData)
        return false;

    auto const type = fileData->GetType();
    if (m_data.Components[type])
        return false;

    m_data.Components[type] =
    {
        .CompositeToken = compositeToken,
        .FileData = *fileData,
    };
    return true;
}
bool Composite::RemoveComponent(Token64 compositeToken)
{
    for (auto const type : magic_enum::enum_values<ComponentType>())
        if (m_data.Components[type].CompositeToken == compositeToken)
            return ClearComponent(type);

    return false;
}
bool Composite::ClearComponent(ComponentType type)
{
    if (!m_data.Components[type])
        return false;

    m_data.Components[type] = { };
    if (auto const colorType = ComponentColorTypeByType[type]; colorType != ComponentColorType::None)
        m_data.ComponentColors[colorType] = { };

    return true;
}
void Composite::ClearAllComponents()
{
    for (auto& component : m_data.Components)
        component = { };
    for (auto& componentColor : m_data.ComponentColors)
        componentColor = { };
}

Composite::ComponentColors const* Composite::GetComponentColors(Token64 compositeToken) const
{
    for (auto const type : magic_enum::enum_values<ComponentType>())
        if (auto const& component = m_data.Components[type])
            if (component.CompositeToken == compositeToken)
                return &GetComponentColors(type);

    return nullptr;
}
bool Composite::SetComponentColors(ComponentType type, ComponentColors const& colors)
{
    auto const& component = m_data.Components[type];
    if (!component)
        return false;

    auto const colorType = ComponentColorTypeByType[type];
    if (colorType == ComponentColorType::None)
        return false;

    m_data.ComponentColors[colorType] = colors;
    return true;
}
bool Composite::SetComponentColors(Token64 compositeToken, ComponentColors const& colors)
{
    for (auto const type : magic_enum::enum_values<ComponentType>())
        if (auto const& component = m_data.Components[type])
            if (component.CompositeToken == compositeToken)
                return SetComponentColors(type, colors);

    return false;
}
bool Composite::SetComponentColors(ComponentType type, std::span<uint32 const> const& colorDefDataIDs)
{
    if (colorDefDataIDs.size() > 4)
        return false;

    auto const& component = m_data.Components[type];
    if (!component)
        return false;

    auto const colorType = ComponentColorTypeByType[type];
    if (colorType == ComponentColorType::None)
        return false;

    for (auto const& [channel, colorDefDataID] : colorDefDataIDs | std::views::enumerate)
        SetComponentColor(colorType, channel, colorDefDataID, component.FileData.GetColorChannelMaterialType(channel));

    return true;
}
bool Composite::SetComponentColors(Token64 compositeToken, std::span<uint32 const> const& colorDefDataIDs)
{
    for (auto const type : magic_enum::enum_values<ComponentType>())
        if (auto const& component = m_data.Components[type])
            if (component.CompositeToken == compositeToken)
                return SetComponentColors(type, colorDefDataIDs);

    return false;
}
bool Composite::SetComponentColor(ComponentColorType colorType, uint32 channel, uint32 colorDefDataID, uint32 materialType)
{
    if (colorType == ComponentColorType::None)
        return false;

    m_data.ComponentColors[colorType].Channels[channel] = { colorDefDataID, materialType };
    return true;
}
bool Composite::SetComponentColor(ComponentColorType colorType, uint32 channel, Color const& color)
{
    if (colorType == ComponentColorType::None)
        return false;

    m_data.ComponentColors[colorType].Channels[channel] = { color };
    return true;
}
bool Composite::SetComponentColor(ComponentType type, uint32 channel, uint32 colorDefDataID)
{
    if (auto const& component = m_data.Components[type])
        if (auto const colorType = ComponentColorTypeByType[type]; colorType != ComponentColorType::None)
            return SetComponentColor(colorType, channel, colorDefDataID, component.FileData.GetColorChannelMaterialType(channel));

    return false;
}
bool Composite::SetComponentColor(ComponentType type, uint32 channel, Color const& color)
{
    if (m_data.Components[type])
        if (auto const colorType = ComponentColorTypeByType[type]; colorType != ComponentColorType::None)
            return SetComponentColor(colorType, channel, color);

    return false;
}
bool Composite::SetComponentColor(Token64 compositeToken, uint32 channel, uint32 colorDefDataID)
{
    for (auto const type : magic_enum::enum_values<ComponentType>())
        if (auto const& component = m_data.Components[type])
            if (component.CompositeToken == compositeToken)
                return SetComponentColor(type, channel, colorDefDataID);

    return false;
}
bool Composite::SetComponentColor(Token64 compositeToken, uint32 channel, Color const& color)
{
    for (auto const type : magic_enum::enum_values<ComponentType>())
        if (auto const& component = m_data.Components[type])
            if (component.CompositeToken == compositeToken)
                return SetComponentColor(type, channel, color);

    return false;
}

bool Composite::SetEyeColor(ComponentColor const& color)
{
    if (m_data.EyeColor == color)
        return false;

    m_data.EyeColor = color;
    return true;
}
bool Composite::SetHairColor1(ComponentColor const& color)
{
    if (m_data.HairColors[0] == color)
        return false;

    m_data.HairColors[0] = color;
    return true;
}
bool Composite::SetHairColor2(ComponentColor const& color)
{
    if (m_data.HairColors[1] == color)
        return false;

    m_data.HairColors[1] = color;
    return true;
}
bool Composite::SetPatternColor(ComponentColor const& color)
{
    if (m_data.PatternColor == color)
        return false;

    m_data.PatternColor = color;
    return true;
}
bool Composite::SetSkinColor(ComponentColor const& color)
{
    if (m_data.SkinColor == color)
        return false;

    m_data.SkinColor = color;
    return true;
}

void Composite::ApplyAsync()
{
    m_async.Run([this, applied = m_data](Utils::Async::Context context)
    {
        Texture scratchBase { 0x00000000 };
        Texture scratchNormal = { 0xFFFF8080 };
        GeoFilesContainer geoFiles;
        CHECK_ASYNC;
        ApplyInternal(context, applied, scratchBase, scratchNormal, geoFiles);
        CHECK_ASYNC;
        scratchBase.CreateDeviceTexture();
        scratchNormal.CreateDeviceTexture();
        CHECK_ASYNC;
        {
            Utils::Thread::SleepWhile(10ms, [this] { return m_waitingForUpload; }); // Previous (cancelled) async task is currently waiting for upload, let it finish waiting and exit
            CHECK_ASYNC;
            m_waitingForUpload = true;
            auto cleanup = gsl::finally([this] { m_waitingForUpload = false; });
            Utils::Thread::SleepUntil(10ms, [this] { return m_canUpload; });
            CHECK_ASYNC;
            m_scratchBase = std::move(scratchBase);
            m_scratchNormal = std::move(scratchNormal);
            m_geoFilesByAnimationRole = std::move(geoFiles);
        }
        context->Finish();
    });
}
bool Composite::FinishApply()
{
    if (m_waitingForUpload)
    {
        m_canUpload = true;
        Utils::Thread::SleepWhile(10ms, [this] { return m_waitingForUpload; });
        m_canUpload = false;
        return true;
    }

    return false;
}
bool Composite::IsApplied() const
{
    return !m_async.Current();
}

void Composite::ApplyInternal(Utils::Async::Context context, CompositeData const& data, Texture& scratchBase, Texture& scratchNormal, GeoFilesContainer& geoFilesByAnimationRole)
{
    using enum ComponentType;

    magic_enum::containers::array<ComponentType, std::bitset<32>> componentDyeFlags, componentHideFlags, componentSkinFlags;
    for (auto const type : magic_enum::enum_values<ComponentType>())
    {
        if (auto const& component = data.Components[type])
        {
            componentDyeFlags[type] = component.FileData.GetDyeFlags();
            componentHideFlags[type] = component.FileData.GetHideFlags();
            componentSkinFlags[type] = component.FileData.GetSkinFlags();
        }
    }

    auto const combinedHideFlags = ComponentHideFlagsCombine(componentHideFlags);

    struct ComponentCache
    {
        uint32 MeshBase;
        uint32 MeshOverlap;
        bool ShowMesh;
        bool ShowOverlap;
    };
    magic_enum::containers::array<ComponentType, ComponentCache> componentCache;
    std::bitset<32> showSkinTypes;
    for (auto const type : ComponentApplyOrder)
    {
        auto const& component = data.Components[type];
        auto& cache = componentCache[type];
        cache.MeshBase = component ? (uint32)component.FileData["meshBase"] : 0;
        cache.MeshOverlap = component ? (uint32)component.FileData["meshOverlap"] : 0;

        ComponentShouldShow(type, combinedHideFlags, &cache.ShowMesh, &cache.ShowOverlap);
        if (!component || !cache.MeshBase)
            cache.ShowMesh = false;
        if (!component || !cache.MeshOverlap)
            cache.ShowOverlap = false;

        Token64 animRole;
        if (component)
            animRole = component.FileData["animRoleOverride"];
        if (!animRole)
            animRole = data.AnimationRoleToken;

        if (cache.ShowMesh)
        {
            if (component)
                showSkinTypes |= component.FileData.GetShowSkinTypes();
            geoFilesByAnimationRole[animRole].emplace_back(type, cache.MeshBase);
        }
        if (cache.ShowOverlap)
            geoFilesByAnimationRole[animRole].emplace_back(type, cache.MeshOverlap);
    }

    for (auto const type : ComponentApplyOrder)
    {
        CHECK_ASYNC;
        auto const& component = data.Components[type];
        if (!component)
            continue;

        auto const& cache = componentCache[type];

        if (cache.ShowMesh || type < ItemBoots && showSkinTypes.test(std::to_underlying(type)))
        {
            auto dyeFlags = componentDyeFlags[type];
            auto hideFlags = componentHideFlags[type];
            auto skinFlags = componentSkinFlags[type];

            std::array<Color const*, 4> colors;
            switch (type)
            {
                case BodyChest:
                case BodyFeet:
                case BodyHands:
                case BodyLegs:
                case HeadFace:
                case HeadHorns:
                    colors = { &data.SkinColor.Color, &data.PatternColor.Color, &data.HairColors[0].Color };
                    break;
                case HeadBeard:
                case HeadHair:
                    colors = { &data.HairColors[0].Color, &data.HairColors[1].Color };
                    break;
                case ItemBoots:
                case ItemCoat:
                case ItemGloves:
                case ItemHelm:
                case ItemLeggings:
                case ItemMasque:
                case ItemShoulders:
                {
                    auto& channels = data.ComponentColors[ComponentColorTypeByType[type]].Channels;
                    colors = { &channels[0].Color, &channels[1].Color, &channels[2].Color, &channels[3].Color };
                    break;
                }
            }
            if (component.FileData.UseSkinColorAsColorChannel0())
                colors[0] = &data.SkinColor.Color;

            auto const& blitRectSet = G::Game.Composite.GetBlitRects().at((uint32)component.FileData["blitRectIndex"]);
            static auto const loadTexture = [](uint32 fileID)
            {
                if (auto const file = G::Game.Archive.GetFileEntry(fileID))
                    fileID = file->GetBestVersion().ID;
                return G::Game.Texture.Get(fileID, { .KeepPixelsOnCPU = true, .BlockUntilLoaded = true });
            };
            CHECK_ASYNC;
            auto const skinPattern = [type, &data] -> Data::Texture::TextureEntry const*
            {
                if (!data.SkinPattern)
                    return nullptr;

                auto const skinPatterns = data.RaceData["skinPatterns[]"];
                if (skinPatterns.IsArrayEmpty())
                    return nullptr;

                auto const skinPattern = skinPatterns[(data.SkinPattern - 1) % skinPatterns.GetArraySize()];
                uint32 skinPatternFileID = 0;
                switch (type)
                {
                    case BodyChest: skinPatternFileID = skinPattern["chest"]; break;
                    case BodyFeet:  skinPatternFileID = skinPattern["feet" ]; break;
                    case BodyHands: skinPatternFileID = skinPattern["hands"]; break;
                    case BodyLegs:  skinPatternFileID = skinPattern["legs" ]; break;
                    case HeadFace:  skinPatternFileID = skinPattern["face" ]; break;
                    case HeadHorns: skinPatternFileID = skinPattern["ears" ]; break;
                }
                return loadTexture(skinPatternFileID);
            }();
            CHECK_ASYNC;
            auto const textureBase = loadTexture(component.FileData["textureBase"]);
            if (!textureBase)
                continue;
            CHECK_ASYNC;
            auto const maskCut = loadTexture(component.FileData["maskCut"]);
            CHECK_ASYNC;
            auto const maskDye1 = loadTexture(component.FileData["maskDye1"]);
            CHECK_ASYNC;
            auto const maskDye2 = loadTexture(component.FileData["maskDye2"]);
            CHECK_ASYNC;
            auto const maskDye3 = loadTexture(component.FileData["maskDye3"]);
            CHECK_ASYNC;
            auto const maskDye4 = loadTexture(component.FileData["maskDye4"]);
            CHECK_ASYNC;
            auto const textureNormal = loadTexture(component.FileData["textureNormal"]);

            CHECK_ASYNC;
            switch (type)
            {
                case BodyChest:
                case BodyFeet:
                case BodyHands:
                case BodyLegs:
                case HeadFace:
                case HeadHorns:
                {
                    // skin
                    auto const rects = blitRectSet.GetOverlap(type, hideFlags, hideFlags, cache.MeshOverlap);

                    CompositePass const passes[]
                    {
                        { nullptr,     colors[0], 0xC8 },
                        { skinPattern, colors[1], 0x81 },
                        { maskDye1,    colors[2], 0x81 },
                        { maskCut,     nullptr,   0x4  },
                    };
                    scratchBase.Blit(rects, *textureBase);
                    CHECK_ASYNC;
                    scratchBase.Composite(rects, *textureBase, passes, context);
                    CHECK_ASYNC;
                    if (textureNormal)
                        scratchNormal.Blit(rects, *textureNormal);
                    break;
                }
                case HeadBeard:
                case HeadHair:
                {
                    // hair
                    BlitOverlap blitRects;
                    if (type != HeadHair)
                    {
                        blitRectSet.AddRects(blitRects, 11);
                    }
                    else if (cache.MeshOverlap && hideFlags.test(std::to_underlying(HideFlagsBits::HeadHair)))
                    {
                        blitRectSet.AddRects(blitRects, 11);
                    }
                    else
                    {
                        blitRectSet.AddRects(blitRects, 10);
                        if (componentSkinFlags[type].test(std::to_underlying(HideFlagsBits::HeadFace)))
                            blitRectSet.AddRects(blitRects, 11);
                    }

                    auto compositeRects = blitRectSet.GetOverlap(type, hideFlags, hideFlags, cache.MeshOverlap);

                    CompositePass const passes[]
                    {
                        { maskCut,  nullptr,   maskCut ? 0x4 : 0x50 },
                        { maskDye1, colors[0], 0x81 },
                        { maskDye2, colors[1], 0x81 },
                    };
                    scratchBase.Blit(blitRects, compositeRects.GetMin(scratchBase.Size), *textureBase);
                    CHECK_ASYNC;
                    scratchBase.Composite(compositeRects, *textureBase, passes, context);
                    CHECK_ASYNC;
                    if (textureNormal)
                        scratchNormal.Blit(blitRects, compositeRects.GetMin(scratchNormal.Size), *textureNormal);
                    break;
                }
                case ItemBoots:
                case ItemCoat:
                case ItemGloves:
                case ItemHelm:
                case ItemLeggings:
                case ItemMasque:
                case ItemShoulders:
                {
                    // item
                    std::bitset<32> hideFace;
                    if (type == ItemHelm || type == ItemMasque)
                        hideFace.set(std::to_underlying(HideFlagsBits::HeadFace));

                    hideFlags |= hideFace;
                    skinFlags |= hideFace;

                    auto const meshRects = blitRectSet.GetOverlap(type, 0, hideFlags, cache.MeshOverlap);
                    auto const skinRects = blitRectSet.GetOverlap(type, hideFlags, hideFlags & ~skinFlags, cache.ShowOverlap);
                    auto const dyeRects = blitRectSet.GetOverlap(type, hideFlags, hideFlags, cache.ShowOverlap);

                    CompositePass const passes[]
                    {
                        { maskCut,  nullptr,   0x4  },
                        { maskDye1, colors[0], 0x81 },
                        { maskDye2, colors[1], 0x81 },
                        { maskDye3, colors[2], 0x81 },
                        { maskDye4, colors[3], 0x81 },
                    };
                    scratchBase.Blit(skinRects, meshRects.GetMin(scratchBase.Size), *textureBase);
                    CHECK_ASYNC;
                    scratchBase.Composite(dyeRects, meshRects.GetMin(scratchBase.Size), *textureBase, passes, context);
                    CHECK_ASYNC;
                    if (textureNormal)
                        scratchNormal.Blit(skinRects, meshRects.GetMin(scratchNormal.Size), *textureNormal);
                    break;
                }
            }
        }
    }
}

}
