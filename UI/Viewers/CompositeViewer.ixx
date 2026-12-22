export module GW2Viewer.UI.Viewers.CompositeViewer;
import GW2Viewer.Common;
import GW2Viewer.Common.Token64;
import GW2Viewer.Data.Composite.Composite;
import GW2Viewer.Data.Composite.Const;
import GW2Viewer.Data.Composite.DisplaySet;
import GW2Viewer.Data.Composite.Types;
import GW2Viewer.Services.DataLink;
import GW2Viewer.Services.Decorations;
import GW2Viewer.UI.Controls;
import GW2Viewer.UI.Viewers.ViewerWithHistory;
import GW2Viewer.UI.Viewers.ViewerRegistry;
import GW2Viewer.User.Config;
import std;
import magic_enum;
#include "Macros.h"

export namespace GW2Viewer::UI::Viewers
{

struct CompositeViewer : ViewerWithHistory<CompositeViewer, Data::Composite::DisplaySet, { ICON_FA_SHIRT " Composite", "Composite", Category::Uncategorized }, G::Config.UI.Viewers.CompositeViewer>
{
    struct CharCreateLoadout
    {
        std::string_view Profession;
        uint32 Level;
        std::string ToString() const { return std::format("{} {}", Profession, Level ? Level : 80); }
    };

    TargetType DisplaySet;

    bool Cinematic = true;
    bool Grid = false;
    bool Skeleton = false;

    Race Race = Config.DefaultPlayableRace;
    Sex Sex = Config.DefaultPlayableSex;
    CharCreateLoadout const* CharCreateLoadout = nullptr;
    Data::Composite::RaceData const* RaceData = nullptr;
    Data::Composite::Variant const* Variant = nullptr;
    Data::Composite::BoneScale const* BoneScale = nullptr;
    float Scale = 1.0f;
    uint32 SkinStyle = 0;
    uint32 SkinPattern = 0;
    struct Component
    {
        Token64 CompositeToken;
        Data::Content::ContentObject const* ItemDef = nullptr;
        Data::Content::ContentObject const* SkinDef = nullptr;
        Data::Composite::Composite::ComponentColors Colors { };
    };
    magic_enum::containers::array<Data::Composite::ComponentType, Component> Components;
    Component SkinColor, SkinPatternColor, EyeColor, HairColor;

    Component PendingComponent;
    Component* EditedComponent = nullptr;
    uint32 EditedColorChannel = 0;

    std::optional<std::pair<Component*, Token64>> PreviewComponent;
    std::optional<std::pair<Component*, Data::Composite::Composite::ComponentColors>> PreviewColors;
    std::optional<std::pair<std::pair<Component*, uint32>, Data::Composite::Composite::ComponentColors>> PreviewColorsDragDrop;

    Data::Composite::Composite Composite;
    bool Created = false;

    Controls::Model Model { { .Grid = true, .Skeleton = true } };

    struct TextureOptions
    {
        bool Alpha = true;
        bool Fit = true;
        Data::Composite::BlitRectSet const* BlitRectSet = nullptr;
        Data::Composite::Rect const* HighlightedBlitRect = nullptr;
        std::unordered_set<Data::Composite::Rect const*> HiddenBlitRects;
    } TextureBase, TextureNormal;

    bool BoneScalingTranslateRotate = Config.BoneScalingTranslateRotate;

    CompositeViewer(uint32 id, bool newTab) : CompositeViewer(id, newTab, { }) { }
    CompositeViewer(uint32 id, bool newTab, TargetType displaySet) : Base(id, newTab), DisplaySet(displaySet) { }

    TargetType GetCurrent() const override { return DisplaySet; }
    bool IsCurrent(TargetType target) const override { return false; }

    std::string Title() override;
    bool CanDelete() override;
    void Update() override;
    void Draw() override;

    void Clear(bool initDefault = false, bool initHead = true);
    void RecreateComposite();
    void UpdateComposite();
    void UpdateBoneScale();
    void UpdateGrid();
    void UpdateSkeleton();

    Token64 GetDisplayedComponentToken(Component const& component);
    Data::Composite::Composite::ComponentColors const& GetDisplayedComponentColors(Component const& component);

    template<typename T>
    struct ImportTab
    {
        std::string Input;
        T Data;
        bool Success = false;
    };
    struct
    {
        ImportTab<Services::DataLink::FashionGear> Fashion;
        ImportTab<Services::Decorations::ArmorDisplay> ArmorDisplay;
    } Import;
    bool ImportCharCreateLoadout(struct CharCreateLoadout const& loadout);
    bool ImportFashion(std::string_view dataLink);
    bool ImportArmorDisplay(std::string_view payload);

    template<typename T>
    struct ExportTab
    {
        T Data;
        std::string Output;
        std::string Issues;
    };
    struct
    {
        ExportTab<Services::DataLink::FashionGear> Fashion;
        ExportTab<Services::Decorations::ArmorDisplay> ArmorDisplay;
    } Export;
    void UpdateExport();

    struct
    {
        std::string Name;
    } Preset;
    void LoadPreset(User::Config::UI::Viewers::CompositeViewer::Preset const& preset, bool appearance, bool armor);
    void SavePreset(User::Config::UI::Viewers::CompositeViewer::Preset& preset) const;

    template<typename T>
    struct ComponentPopupTab
    {
        std::string FilterString;
        std::vector<T const*> FilteredList;
        bool Reload = false;
    };
    struct
    {
        ImGuiID ID;
        ImVec2 Pos;
        std::optional<Data::Composite::ComponentType> FilterType;
        ComponentPopupTab<Data::Composite::FileData> Token;
        ComponentPopupTab<Data::Content::ContentObject> ItemDef;
        ComponentPopupTab<Data::Content::ContentObject> SkinDef;
        bool ReplaceColors = false;
    } ComponentPopup;
    void OpenComponentPopup(Component& component, ImVec2 pos, std::optional<Data::Composite::ComponentType> filterType = { });
    void DrawComponentPopup();

    struct ColorPaletteEntry { uint32 Index, SortHue, SortMaterial, SortSet, MTX; };
    template<typename T>
    struct ColorPopupTab
    {
        std::string FilterString;
        std::vector<T const*> FilteredList;
        std::unordered_map<T const*, ColorPaletteEntry> ColorPaletteEntries;
        bool Reload = false;
        bool Grid = true;
        bool ResetSorting, ResetSortingGrid = false;
    };
    struct
    {
        ImGuiID ID;
        ImVec2 Pos;
        Data::Content::ContentObject const* ColorPalette;
        Data::Content::ContentObject const* SelectedColorPalette = nullptr;
        ColorPopupTab<Data::Content::ContentObject> ColorPaletteDef;
    } ColorPopup;
    void OpenColorPopup(Component& component, uint32 channel, Data::Content::ContentObject const& colorPaletteDef, ImVec2 pos);
    void DrawColorPopup();
    bool DrawColorButton(char const* id, Data::Content::ContentObject const& colorPaletteDef, Data::Composite::Color const& colorShift, bool mtx = false, bool notExported = false);
    void DrawColorRect(char const* id, Data::Content::ContentObject const& colorPaletteDef, Data::Composite::Color const& colorShift);
    void DrawColorRect(char const* id, uint32 color, bool outline = false);
};

}
