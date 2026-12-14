export module GW2Viewer.Data.Composite.Composite;
import GW2Viewer.Common;
import GW2Viewer.Common.Token64;
import GW2Viewer.Data.Composite.Const;
import GW2Viewer.Data.Composite.Types;
import GW2Viewer.Data.Pack.PackFile;
import GW2Viewer.Data.Texture;
import GW2Viewer.UI.ImGui;
import GW2Viewer.Utils.Async;
import std;
import magic_enum;

export namespace GW2Viewer::Data::Composite
{

struct Composite
{
    struct Component
    {
        Token64 CompositeToken;
        FileData FileData;

        operator bool() const { return CompositeToken; }
    };
    struct ComponentColor
    {
        uint32 ColorDefDataID = 0;
        Color Color;

        ComponentColor() { }
        ComponentColor(uint32 colorDefDataID, uint32 materialType = 0);
        ComponentColor(Content::ContentObject const& colorDef, uint32 materialType = 0);
        ComponentColor(Data::Composite::Color const& color) : Color(color) { }

        bool operator==(ComponentColor const&) const = default;
    };
    struct ComponentColors
    {
        std::array<ComponentColor, 4> Channels;

        bool operator==(ComponentColors const&) const = default;
    };
    using GeoFilesContainer = std::unordered_map<Token64, std::vector<std::tuple<ComponentType, uint32>>>;

    Token64 GetRaceToken() const { return m_data.RaceToken; }
    RaceData const& GetRaceData() const { return m_data.RaceData; }
    bool SetRaceToken(Token64 raceToken);
    bool SetRaceSex(Race race, Sex sex);

    uint32 GetSkinStyleCount() const;
    uint32 GetSkinStyle() const { return m_data.SkinStyle; }
    bool SetSkinStyle(uint32 index);

    uint32 GetSkinPatternCount() const;
    uint32 GetSkinPattern() const { return m_data.SkinPattern; }
    bool SetSkinPattern(uint32 index);

    bool AddSkinComponents();

    bool HasComponent(ComponentType type) const { return GetComponent(type); }
    Component const& GetComponent(ComponentType type) const { return m_data.Components[type]; }
    Component const* GetComponent(Token64 compositeToken) const;
    bool AddComponent(Token64 compositeToken);
    bool RemoveComponent(Token64 compositeToken);
    bool ClearComponent(ComponentType type);
    void ClearAllComponents();

    ComponentColors const& GetComponentColors(ComponentColorType colorType) const { return m_data.ComponentColors[colorType]; }
    ComponentColors const& GetComponentColors(ComponentType type) const { return GetComponentColors(ComponentColorTypeByType[type]); }
    ComponentColors const* GetComponentColors(Token64 compositeToken) const;
    bool SetComponentColors(ComponentType type, ComponentColors const& colors);
    bool SetComponentColors(Token64 compositeToken, ComponentColors const& colors);
    bool SetComponentColors(ComponentType type, std::span<uint32 const> const& colorDefDataIDs);
    bool SetComponentColors(Token64 compositeToken, std::span<uint32 const> const& colorDefDataIDs);
    bool SetComponentColor(ComponentColorType colorType, uint32 channel, uint32 colorDefDataID, uint32 materialType);
    bool SetComponentColor(ComponentColorType colorType, uint32 channel, Color const& color);
    bool SetComponentColor(ComponentType type, uint32 channel, uint32 colorDefDataID);
    bool SetComponentColor(ComponentType type, uint32 channel, Color const& color);
    bool SetComponentColor(Token64 compositeToken, uint32 channel, uint32 colorDefDataID);
    bool SetComponentColor(Token64 compositeToken, uint32 channel, Color const& color);

    ComponentColor const& GetEyeColor() const { return m_data.EyeColor; }
    ComponentColor const& GetHairColor1() const { return m_data.HairColors[0]; }
    ComponentColor const& GetHairColor2() const { return m_data.HairColors[1]; }
    ComponentColor const& GetPatternColor() const { return m_data.PatternColor; }
    ComponentColor const& GetSkinColor() const { return m_data.SkinColor; }
    bool SetEyeColor(ComponentColor const& color);
    bool SetHairColor1(ComponentColor const& color);
    bool SetHairColor2(ComponentColor const& color);
    bool SetPatternColor(ComponentColor const& color);
    bool SetSkinColor(ComponentColor const& color);

    void ApplyAsync();
    bool FinishApply();
    bool IsApplied() const;

    auto GetBaseTexture() const { return m_scratchBase.DeviceTexture.get(); }
    auto GetNormalTexture() const { return m_scratchNormal.DeviceTexture.get(); }
    auto& GetGeoFilesByAnimationRole() const { return m_geoFilesByAnimationRole; }

private:
    Utils::Async::Scheduler m_async { true };

    struct CompositePass
    {
        Texture::TextureEntry const* MaskData;
        Color const* ColorShift;
        uint32 Flags;
    };
    struct Texture
    {
        ImVec2i Size;
        std::vector<Pixel> Data;
        std::unique_ptr<Data::Texture::Texture> DeviceTexture;

        Texture(Pixel fill) : Size(TextureSize, TextureSize), Data(Size.x * Size.y, fill) { }

        void Blit(Rect const& rect, ImVec2i sourceOffset, Data::Texture::TextureEntry const& texture);
        void Blit(BlitOverlap const& overlap, ImVec2i sourceOffset, Data::Texture::TextureEntry const& texture);
        void Blit(BlitOverlap const& overlap, Data::Texture::TextureEntry const& texture);
        void ColorShift(Rect const& rect, ImVec2i sourceOffset, Data::Texture::TextureEntry const& texture, Color const& colorShift, Data::Texture::TextureEntry const* maskData = nullptr);
        void ColorShift(BlitOverlap const& overlap, ImVec2i sourceOffset, Data::Texture::TextureEntry const& texture, Color const& colorShift, Data::Texture::TextureEntry const* maskData = nullptr);
        void ColorShift(BlitOverlap const& overlap, Data::Texture::TextureEntry const& texture, Color const& colorShift, Data::Texture::TextureEntry const* maskData = nullptr);
        void Cut(Rect const& rect, ImVec2i sourceOffset, Data::Texture::TextureEntry const& texture, Data::Texture::TextureEntry const& maskData);
        void Cut(BlitOverlap const& overlap, ImVec2i sourceOffset, Data::Texture::TextureEntry const& texture, Data::Texture::TextureEntry const& maskData);
        void Cut(BlitOverlap const& overlap, Data::Texture::TextureEntry const& texture, Data::Texture::TextureEntry const& maskData);
        void Composite(BlitOverlap const& overlap, ImVec2i sourceOffset, Data::Texture::TextureEntry const& texture, CompositePass const& pass);
        void Composite(BlitOverlap const& overlap, ImVec2i sourceOffset, Data::Texture::TextureEntry const& texture, std::span<CompositePass const> passes, Utils::Async::Context context);
        void Composite(BlitOverlap const& overlap, Data::Texture::TextureEntry const& texture, std::span<CompositePass const> passes, Utils::Async::Context context);

        void CreateDeviceTexture();
    };
    Texture m_scratchBase { 0x00000000 };
    Texture m_scratchNormal { 0xFFFF8080 };
    bool m_waitingForUpload = false;
    bool m_canUpload = false;
    GeoFilesContainer m_geoFilesByAnimationRole;

    struct CompositeData
    {
        magic_enum::containers::array<ComponentType, Component> Components;
        magic_enum::containers::array<ComponentColorType, ComponentColors> ComponentColors;
        ComponentColor EyeColor;
        ComponentColor HairColors[2];
        ComponentColor PatternColor;
        ComponentColor SkinColor;
        uint32 SkinStyle = 0;
        uint32 SkinPattern = 0;
        Token64 AnimationRoleToken;
        Token64 BeardToken;
        Token64 EarsToken;
        Token64 FaceToken;
        Token64 HairToken;
        Token64 RaceToken;
        Token64 VariantToken;
        Token64 PermutationToken;
        RaceData RaceData;
    };
    CompositeData m_data;

    static void ApplyInternal(Utils::Async::Context context, CompositeData const& data, Texture& scratchBase, Texture& scratchNormal, GeoFilesContainer& geoFilesByAnimationRole);
};

}
