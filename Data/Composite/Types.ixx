export module GW2Viewer.Data.Composite.Types;
import GW2Viewer.Common;
import GW2Viewer.Common.Token64;
import GW2Viewer.Data.Composite.Const;
import GW2Viewer.Data.Content;
import GW2Viewer.Data.Pack.PackFile;
import GW2Viewer.UI.ImGui;
import std;
import directxtk;

DirectX::SimpleMath::Matrix; // Workaround for MSVC bug

export namespace GW2Viewer::Data::Composite
{

struct Color
{
    float Brightness = 0.0f;
    float Contrast = 1.0f;
    float Hue = 0.0f;
    float Saturation = 1.0f;
    float Lightness = 1.0f;

    Color(float brightness = 0.0f, float contrast = 1.0f, float hue = 0.0f, float saturation = 1.0f, float lightness = 1.0f) : Brightness(brightness), Contrast(contrast), Hue(hue), Saturation(saturation), Lightness(lightness) { UpdateColorShiftMatrix(); }
    Color(Pack::Layout::Traversal::FieldIterator const& fields);
    Color(Content::ContentObject const& colorDef, uint32 materialType);

    void UpdateColorShiftMatrix();

    Matrix const& GetColorShiftMatrix() const { return m_matrix; }
    void ApplyColorShift(Vector3& color) const { Vector3::Transform(color, GetColorShiftMatrix(), color); }
    Vector3 GetColorShifted(Vector3 const& color) const { return Vector3::Transform(color, GetColorShiftMatrix()); }

    auto GetIdentity() const { return std::tie(Brightness, Contrast, Hue, Saturation, Lightness); }
    bool operator==(Color const& other) const { return GetIdentity() == other.GetIdentity(); }

private:
    Matrix m_matrix;
};

union Pixel
{
    struct { byte R, G, B, A; };
    byte Components[4];
    uint32 Raw;

    Pixel(uint32 raw) : Raw(raw) { }
    Pixel(Vector4 rgba) : R(std::clamp(rgba.x, 0.0f, 1.0f) * 255), G(std::clamp(rgba.y, 0.0f, 1.0f) * 255), B(std::clamp(rgba.z, 0.0f, 1.0f) * 255), A(std::clamp(rgba.w, 0.0f, 1.0f) * 255) { }
    Pixel(Vector3 rgb) : R(std::clamp(rgb.x, 0.0f, 1.0f) * 255), G(std::clamp(rgb.y, 0.0f, 1.0f) * 255), B(std::clamp(rgb.z, 0.0f, 1.0f) * 255), A(255) { }

    operator Vector4() const { return { R / 255.0f, G / 255.0f, B / 255.0f, A / 255.0f }; }
    operator Vector3() const { return { R / 255.0f, G / 255.0f, B / 255.0f }; }

    void ColorShift(Pixel source, Color const& colorShift, byte mask);
    void Cut(Pixel source, byte mask, bool sourceAlphaTest = true);
};
static_assert(sizeof(Pixel) == sizeof(uint32));

struct Rect
{
    ImVec2i Min;
    ImVec2i Max;
};

struct BlitOverlap
{
    std::vector<Rect> Rects;

    ImVec2i GetMin(ImVec2i textureSize) const
    {
        auto min = textureSize;
        for (auto const& rect : Rects)
        {
            min.x = std::min(min.x, rect.Min.x);
            min.y = std::min(min.y, rect.Min.y);
        }
        if (!(min.x < textureSize.x || min.y < textureSize.y))
            std::terminate();

        return min;
    }
};

struct BlitRectSet
{
    std::wstring Name;
    ImVec2i Size;
    std::vector<Rect> Rects;
    std::vector<uint32> RectIndex;

    void AddRects(BlitOverlap& overlap, uint32 baseIndex) const;
    BlitOverlap GetOverlap(ComponentType baseRegion, std::bitset<32> hideFlags, std::bitset<32> fileDataHideFlags, bool fileDataHasMeshOverlap) const;
};

struct BoneScale : Pack::Layout::Traversal::FieldIterator
{
    BoneScale(FieldIterator const& itr) : FieldIterator(itr) { }

    std::wstring Name;
};

struct FileData : Pack::Layout::Traversal::FieldIterator
{
    FileData() { }
    FileData(FieldIterator const& itr) : FieldIterator(itr) { }

    Token64 GetName() const { return (*this)["name"]; }
    ComponentType GetType() const { return (ComponentType)(uint32)(*this)["type"]; }
    std::bitset<32> GetFlags() const { return (*this)["flags"]; }
    uint32 GetDyeFlags() const { return (*this)["dyeFlags"]; }
    std::bitset<32> GetHideFlags() const { return (*this)["hideFlags"]; }
    std::bitset<32> GetSkinFlags() const { return (*this)["skinFlags"]; }

    bool UseSkinColorAsColorChannel0() const { return GetFlags().test(1); }
    bool HasColorChannel(uint32 channel) const { return GetColorChannelMaskFileID(channel); }
    uint32 GetColorChannelsCount() const { return HasColorChannel(0) + HasColorChannel(1) + HasColorChannel(2) + HasColorChannel(3); }
    uint32 GetColorChannelMaterialType(uint32 channel) const { return 1 + (GetDyeFlags() >> 2 * channel) % 4; }
    uint32 GetColorChannelMaskFileID(uint32 channel) const
    {
        char field[9] = "maskDye1";
        field[7] += channel;
        return (*this)[(char const*)field];
    }
    std::bitset<32> GetShowSkinTypes() const
    {
        std::bitset<32> types;
        auto const skinFlags = GetSkinFlags();
        if (skinFlags.test(std::to_underlying(HideFlagsBits::BodyChest)))
            types.set(std::to_underlying(ComponentType::BodyChest));
        if (skinFlags.test(std::to_underlying(HideFlagsBits::BodyFeet)))
            types.set(std::to_underlying(ComponentType::BodyFeet));
        if (skinFlags.test(std::to_underlying(HideFlagsBits::BodyHands)))
            types.set(std::to_underlying(ComponentType::BodyHands));
        if (skinFlags.test(std::to_underlying(HideFlagsBits::BodyLegs)))
            types.set(std::to_underlying(ComponentType::BodyLegs));
        return types;
    }
};

struct Variant : Pack::Layout::Traversal::FieldIterator
{
    Variant(FieldIterator const& itr) : FieldIterator(itr) { }

    struct Component
    {
        Token64 NameToken;
        Color Colors[4];
    };
    auto GetComponents() const
    {
        std::vector<Component> result;
        result.reserve((*this)["components[]"].GetArraySize());
        for (auto const component : (*this)["components"])
        {
            auto& comp = result.emplace_back(component["nameToken"]);
            comp.Colors[0] = component["color0"];
            comp.Colors[1] = component["color1"];
            comp.Colors[2] = component["color2"];
            comp.Colors[3] = component["color3"];
        }
        return result;
    }
    Color GetEyeColor() const { return (*this)["eyeColor"]; }
    Color GetHairColor() const { return (*this)["hairColor"]; }
    Color GetHairColor2() const { return (*this)["hairColor2"]; }
    Color GetPatternColor() const { return (*this)["patternColor"]; }
    Color GetSkinColor() const { return (*this)["skinColor"]; }
};

struct RaceData : Pack::Layout::Traversal::FieldIterator
{
    RaceData() { }
    RaceData(FieldIterator const& itr) : FieldIterator(itr) { }

    std::vector<BoneScale> BoneScales;
    std::unordered_map<Token64, FileData> FileData;
    std::unordered_map<Token64, Variant> Variants;
    std::unordered_map<Token64, uint32> AnimationOverrides;

    uint32 GetSkeletonFileID(Token64 animationRole) const
    {
        auto const itr = AnimationOverrides.find(animationRole);
        return itr != AnimationOverrides.end() ? itr->second : (uint32)(*this)["skeletonFile"];
    }
    struct FileData const* GetFileData(Token64 compositeToken) const
    {
        if (auto const itr = FileData.find(compositeToken); itr != FileData.end())
            return &itr->second;

        if (auto const refRace = GetRefRace())
            return refRace->GetFileData(compositeToken);

        return nullptr;
    }
    RaceData const* GetRefRace() const;
};

}
