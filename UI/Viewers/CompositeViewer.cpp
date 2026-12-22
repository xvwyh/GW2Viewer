module GW2Viewer.UI.Viewers.CompositeViewer;
import GW2Viewer.Common.Time;
import GW2Viewer.Content;
import GW2Viewer.Data.Content.Mangling;
import GW2Viewer.Data.Game;
import GW2Viewer.Data.Model;
import GW2Viewer.Data.Text.Format;
import GW2Viewer.Data.Texture;
import GW2Viewer.Services.DataLink;
import GW2Viewer.Services.Decorations;
import GW2Viewer.UI.ImGui;
import GW2Viewer.UI.Notifications;
import GW2Viewer.UI.Windows.Settings;
import GW2Viewer.Utils;
import GW2Viewer.Utils.Container;
import GW2Viewer.Utils.Encoding;
import GW2Viewer.Utils.Enum;
import GW2Viewer.Utils.Math;
import GW2Viewer.Utils.Scan;
import GW2Viewer.Utils.Sort;
import GW2Viewer.Utils.String;
import GW2Viewer.Utils.Visitor;
import directxtk;
#include "Macros.h"

namespace GW2Viewer::UI::Viewers
{

static auto& Config = G::Config.UI.Viewers.CompositeViewer;
inline static auto& SettingsSection = G::Windows::Settings.AddSection({
    .Name = "CompositeViewer",
    .Category = Windows::Settings::Category::Viewers,
    .Draw = []
    {
        I::AlignTextToFramePadding();
        I::TextUnformatted("Defaults:");
        using Defaults = User::Config::UI::Viewers::CompositeViewer::Defaults;
        I::RadioButton("Playable", (int*)&Config.Default, (int)Defaults::Playable);
        if (scoped::Indent(I::GetFrameHeight() + I::GetStyle().ItemInnerSpacing.x))
        if (scoped::Disabled(Config.Default != Defaults::Playable))
        {
            I::SetNextItemWidth(80);
            Controls::FilteredComboBox("##DefaultPlayableRace", Config.DefaultPlayableRace, std::array { Race::Asura, Race::Charr, Race::Human, Race::Norn, Race::Sylvari });
            I::SameLine();
            I::SetNextItemWidth(80);
            Controls::FilteredComboBox("##DefaultPlayableSex", Config.DefaultPlayableSex, std::array { Sex::Male, Sex::Female });
        }
        I::RadioButton("Import Fashion Gear DataLink", (int*)&Config.Default, (int)Defaults::ImportFashion);
        if (scoped::Indent(I::GetFrameHeight() + I::GetStyle().ItemInnerSpacing.x))
        if (scoped::Disabled(Config.Default != Defaults::ImportFashion))
        {
            I::SetNextItemWidth(80);
            Controls::FilteredComboBox("##DefaultImportFashionRace", Config.DefaultImportFashionRace, std::array { Race::Asura, Race::Charr, Race::Human, Race::Norn, Race::Sylvari });
            I::SameLine();
            I::SetNextItemWidth(80);
            Controls::FilteredComboBox("##DefaultImportFashionSex", Config.DefaultImportFashionSex, std::array { Sex::Male, Sex::Female });
            I::SameLine();
            I::SetNextItemWidth(-FLT_MIN);
            if (scoped::WithColorVar(ImGuiCol_Text, G::Services::DataLink.ParseFashionGear(Config.DefaultImportFashionDataLink) ? I::GetColorU32(ImGuiCol_Text) : 0xFF0000FF))
                I::InputTextWithHint("##DefaultImportFashionDataLink", "[&AAA]", &Config.DefaultImportFashionDataLink);
        }
        I::RadioButton("Import Homestead Armor Display Case Payload", (int*)&Config.Default, (int)Defaults::ImportArmorDisplay);
        if (scoped::Indent(I::GetFrameHeight() + I::GetStyle().ItemInnerSpacing.x))
        if (scoped::Disabled(Config.Default != Defaults::ImportArmorDisplay))
        {
            I::SetNextItemWidth(-FLT_MIN);
            if (scoped::WithColorVar(ImGuiCol_Text, G::Services::Decorations.ParseArmorDisplay(1, Config.DefaultImportArmorDisplay) ? I::GetColorU32(ImGuiCol_Text) : 0xFF0000FF))
                I::InputTextWithHint("##DefaultImportArmorDisplay", "AAA;AAA;AAA;pose", &Config.DefaultImportArmorDisplay);
        }
        I::RadioButton("Load Saved Preset", (int*)&Config.Default, (int)Defaults::LoadPreset);
        if (scoped::Indent(I::GetFrameHeight() + I::GetStyle().ItemInnerSpacing.x))
        if (scoped::Disabled(Config.Default != Defaults::LoadPreset))
        {
            I::SetNextItemWidth(-FLT_MIN);
            Controls::FilteredComboBox("##Presets", Config.DefaultLoadPresetName, Config.Presets | std::views::keys);
        }
        I::Separator();
        I::Checkbox("Apply components and colors immediately on selection", &Config.ApplyOnSelect);
        I::Checkbox("Use Translation and Rotation from Bone Scales (untested and likely broken)", &Config.BoneScalingTranslateRotate);
    }
});

struct CompositeViewer::CharCreateLoadout CharCreateLoadouts[]
{
    { "Elementalist", 1 }, { "Elementalist", 0 },
    { "Engineer",     1 }, { "Engineer",     0 },
    { "Guardian",     1 }, { "Guardian",     0 },
    { "Mesmer",       1 }, { "Mesmer",       0 },
    { "Necromancer",  1 }, { "Necromancer",  0 },
    { "Ranger",       1 }, { "Ranger",       0 },
    { "Revenant",     1 }, { "Revenant",     0 },
    { "Thief",        1 }, { "Thief",        0 },
    { "Warrior",      1 }, { "Warrior",      0 },
};

std::string CompositeViewer::Title()
{
    if (RaceData)
    {
        if (Variant)
            return std::format(ICON_FA_SHIRT " <c=#8>{}</c> {}", Utils::Encoding::ToUTF8((*RaceData)["name"]), ((Token64)(*Variant)["token"]).GetString().data());

        return std::format(ICON_FA_SHIRT " {}", Utils::Encoding::ToUTF8((*RaceData)["name"]));
    }

    return std::format(ICON_FA_SHIRT " {} {}", Race, Sex);
}

bool CompositeViewer::CanDelete()
{
    return Composite.IsApplied();
}

void CompositeViewer::Update()
{
    if (!G::Game.Composite.IsLoaded() || !G::Game.Content.IsLoaded())
        return;

    if (!std::exchange(Created, true))
    {
        Clear(true);
        UpdateComposite();
    }

    // In Update() so that it can finish even if the viewer is not visible, otherwise Composite's Utils::Async::Scheduler might prevent shutdown
    if (Composite.FinishApply())
    {
        // Ugly hack, as we're recreating the entire scene every time the composite updates.
        // Ideally we should make it possible to just delete the model, either entirely, or specific components.
        // But it would require a bit too much work to improve the model viewer capabilities, so this will do for now.
        bool const restore = Model.Scene.get();
        Vector3 light, target;
        ImVec4 background;
        float radius = 10;
        Radians yaw, pitch, roll;
        bool alphaTest;
        if (restore)
        {
            light = Model.Scene->GetLightDirection();
            background = Model.Scene->GetBackgroundColor();
            alphaTest = Model.Scene->GetBasicMaterial().GetAlphaTestTransparency();
            target = Model.GetCamera()->GetTarget();
            radius = Model.GetCamera()->GetRadius();
            yaw = Model.GetCamera()->GetYaw();
            pitch = Model.GetCamera()->GetPitch();
            roll = Model.GetCamera()->GetRoll();
        }
        Model = Controls::Model
        { {
            .Grid = true,
            .Skeleton = true,
        } };
        for (auto const& [animationRole, files] : Composite.GetGeoFilesByAnimationRole())
        {
            for (auto const& [type, file] : files)
            {
                Model.Load(
                {
                    .FileID = file,
                    .PermutationToken = Cinematic ? "cinematic" : "",
                    .BlitTextures =
                    {
                        { "base", Composite.GetBaseTexture() },
                        { "normalmap", Composite.GetNormalTexture() },
                    },
                    .ColorShifts =
                    {
                        { "hseyea", GetDisplayedComponentColors(EyeColor).Channels[0].Color.GetColorShiftMatrix() },
                        { "hsvsfta", GetDisplayedComponentColors(HairColor).Channels[0].Color.GetColorShiftMatrix() },
                        { "hsvsftd", GetDisplayedComponentColors(HairColor).Channels[1].Color.GetColorShiftMatrix() },
                    },
                });
            }
        }
        if (Model.Scene) // In case loading fails
        {
            if (restore)
            {
                Model.Scene->SetLightDirection(light);
                Model.Scene->SetBackgroundColor(background);
                Model.Scene->GetBasicMaterial().SetAlphaTestTransparency(alphaTest);
                Model.GetCamera()->SetTarget(target);
                Model.GetCamera()->SetRadius(radius);
                Model.GetCamera()->SetYaw(yaw);
                Model.GetCamera()->SetPitch(pitch);
                Model.GetCamera()->SetRoll(roll);
            }
            else
            {
                Model.Scene->GetBasicMaterial().SetAlphaTestTransparency(true);
                Model.GetCamera()->SetTarget(Model.GetCamera()->GetTarget() * Vector3::UnitZ); // Center the camera on the character initially, without this charr tails will offset the camera too far
                Model.GetCamera()->SetRadius(Model.GetCamera()->GetRadius());
                Model.GetCamera()->SetPitch(Model.GetCamera()->GetPitch() / 3.0f);
            }
        }
        UpdateBoneScale();
        UpdateGrid();
        UpdateSkeleton();
    }
}

void CompositeViewer::Draw()
{
    if (!G::Game.Composite.IsLoaded() || !G::Game.Content.IsLoaded())
    {
        I::RenderTextClipped(I::GetCursorScreenPos(), I::GetCursorScreenPos() + I::GetContentRegionAvail(), "Loading content and composite data...", nullptr, nullptr, { 0.5f, 0.5f });
        return;
    }

    if (!Created)
        return;

    if (scoped::Child("Inputs", { 300, -FLT_MIN }, ImGuiChildFlags_FrameStyle | ImGuiChildFlags_ResizeX, ImGuiWindowFlags_NoSavedSettings))
    {
        //DrawHistoryButtons();
        //I::SameLine();

        ComponentPopup.ID = I::GetID("ComponentPopup");
        ColorPopup.ID = I::GetID("ColorPopup");

        if (scoped::WithCursorOffset(I::GetContentRegionAvail().x - I::GetFrameHeight(), 0))
            SettingsSection.DrawPopupButton();

        auto onExportTab = false;
        if (scoped::TabBar("Create"))
        {
            I::PushStyleVarY(ImGuiStyleVar_ItemSpacing, 0);
            if (scoped::TabItem("Playable"))
            {
                I::PopStyleVar();
                if (scoped::Child("Container", { }, ImGuiChildFlags_Borders | ImGuiChildFlags_FrameStyle | ImGuiChildFlags_AutoResizeY))
                {
                    if (scoped::WithStyleVar(ImGuiStyleVar_CellPadding, ImVec2(2, 0)))
                    if (scoped::Table("RaceSex", 3, ImGuiTableFlags_NoSavedSettings, { -FLT_MIN, 0 }))
                    {
                        I::TableSetupColumn("Race", ImGuiTableColumnFlags_WidthStretch, 1);
                        I::TableSetupColumn("Sex", ImGuiTableColumnFlags_WidthStretch, 1);
                        I::TableSetupColumn("CharCreate Loadout", ImGuiTableColumnFlags_WidthStretch, 2);
                        I::TableNextRow();

                        I::TableNextColumn();
                        I::AlignTextToFramePadding();
                        if (scoped::WithStyleVarY(ImGuiStyleVar_ItemSpacing, 0))
                            I::TextUnformatted("<c=#8>Race</c>");
                        I::SetNextItemWidth(-FLT_MIN);
                        if (Controls::FilteredComboBox("##Race", Race, std::array { Race::Asura, Race::Charr, Race::Human, Race::Norn, Race::Sylvari }))
                        {
                            RaceData = nullptr;
                            Variant = nullptr;
                            RecreateComposite();
                        }

                        I::TableNextColumn();
                        I::AlignTextToFramePadding();
                        if (scoped::WithStyleVarY(ImGuiStyleVar_ItemSpacing, 0))
                            I::TextUnformatted("<c=#8>Sex</c>");
                        I::SetNextItemWidth(-FLT_MIN);
                        if (Controls::FilteredComboBox("##Sex", Sex, std::array { Sex::Male, Sex::Female }))
                        {
                            RaceData = nullptr;
                            Variant = nullptr;
                            RecreateComposite();
                        }

                        I::TableNextColumn();
                        I::AlignTextToFramePadding();
                        if (scoped::WithStyleVarY(ImGuiStyleVar_ItemSpacing, 0))
                            I::TextUnformatted("<c=#8>CharCreate Loadout</c>");
                        I::SetNextItemWidth(-FLT_MIN);
                        std::vector<struct CharCreateLoadout const*> items { nullptr };
                        items.append_range(CharCreateLoadouts | std::views::transform(proj::addressof));
                        if (Controls::FilteredComboBox("##CharCreateLoadout", CharCreateLoadout, items, {
                            .Formatter = [](struct CharCreateLoadout const* loadout) { return loadout ? loadout->ToString() : "<none>"; },
                        }))
                        {
                            if (CharCreateLoadout)
                            {
                                RaceData = nullptr;
                                Variant = nullptr;
                                RecreateComposite();
                            }
                        }
                    }
                }
            }
            if (scoped::TabItem("NPC"))
            {
                I::PopStyleVar();
                if (scoped::Child("Container", { }, ImGuiChildFlags_Borders | ImGuiChildFlags_FrameStyle | ImGuiChildFlags_AutoResizeY))
                {
                    if (scoped::WithStyleVar(ImGuiStyleVar_CellPadding, ImVec2(2, 0)))
                    if (scoped::Table("RaceTokenVariant", 2, ImGuiTableFlags_NoSavedSettings, { -FLT_MIN, 0 }))
                    {
                        I::TableSetupColumn("RaceToken", ImGuiTableColumnFlags_WidthStretch);
                        I::TableSetupColumn("Variant", ImGuiTableColumnFlags_WidthStretch);
                        I::TableNextRow();

                        I::TableNextColumn();
                        I::AlignTextToFramePadding();
                        if (scoped::WithStyleVarY(ImGuiStyleVar_ItemSpacing, 0))
                            I::TextUnformatted("<c=#8>RaceToken</c>");
                        I::SetNextItemWidth(-FLT_MIN);
                        if (Controls::FilteredComboBox("##RaceToken", RaceData, Utils::Sort::ComplexSorted(G::Game.Composite.GetRaceSexData() | std::views::values, false, [](Data::Composite::RaceData const* raceData) { return (std::wstring_view)(*raceData)["name"]; }),
                        {
                            .Formatter = [](Data::Composite::RaceData const* raceData) { return raceData ? Utils::Encoding::ToUTF8((*raceData)["name"]) : "##Empty"; },
                        }))
                        {
                            Variant = nullptr;
                            RecreateComposite();
                        }

                        I::TableNextColumn();
                        I::AlignTextToFramePadding();
                        if (scoped::WithStyleVarY(ImGuiStyleVar_ItemSpacing, 0))
                            I::TextUnformatted("<c=#8>Variant</c>");
                        I::SetNextItemWidth(-FLT_MIN);
                        std::vector<Data::Composite::Variant const*> variants;
                        if (RaceData)
                        {
                            variants.assign_range(RaceData->Variants | std::views::values | std::views::transform(proj::addressof));
                            Utils::Sort::ComplexSort(variants, false, [](Data::Composite::Variant const* variant) { return std::string(((Token64)(*variant)["token"]).GetString().data()); });
                        }
                        if (Controls::FilteredComboBox("##Variant", Variant, variants,
                        {
                            .Formatter = [](Data::Composite::Variant const* variant) { return variant ? std::string(((Token64)(*variant)["token"]).GetString().data()) : "##Empty"; },
                        }))
                            RecreateComposite();
                    }
                }
            }
            if (scoped::TabItem("Import"))
            {
                I::PopStyleVar();
                if (scoped::Child("Container", { }, ImGuiChildFlags_Borders | ImGuiChildFlags_FrameStyle | ImGuiChildFlags_AutoResizeY))
                {
                    if (scoped::WithStyleVar(ImGuiStyleVar_CellPadding, ImVec2(2, 0)))
                    if (scoped::Table("Import", 2, ImGuiTableFlags_NoSavedSettings, { -FLT_MIN, 0 }))
                    {
                        I::TableSetupColumn("Fashion", ImGuiTableColumnFlags_WidthStretch);
                        I::TableSetupColumn("ArmorDisplay", ImGuiTableColumnFlags_WidthStretch);
                        I::TableNextRow();

                        I::TableNextColumn();
                        I::AlignTextToFramePadding();
                        if (scoped::WithStyleVarY(ImGuiStyleVar_ItemSpacing, 0))
                            I::TextUnformatted("<c=#8>Fashion Gear DataLink</c>");
                        if (I::Button(ICON_FA_PASTE "##Fashion"))
                            if ((Import.Fashion.Success = ImportFashion(Import.Fashion.Input = I::GetClipboardText())))
                                UpdateComposite();
                        I::SameLine(0, 0);
                        I::SetNextItemWidth(-FLT_MIN);
                        if (scoped::WithColorVar(ImGuiCol_Text, Import.Fashion.Success ? I::GetColorU32(ImGuiCol_Text) : 0xFF0000FF))
                        if (I::InputTextWithHint("##Fashion", "[&AAA]", &Import.Fashion.Input, ImGuiInputTextFlags_AutoSelectAll) || I::IsItemDeactivatedAfterEdit())
                            if ((Import.Fashion.Success = ImportFashion(Import.Fashion.Input)))
                                UpdateComposite();

                        I::TableNextColumn();
                        I::AlignTextToFramePadding();
                        if (scoped::WithStyleVarY(ImGuiStyleVar_ItemSpacing, 0))
                            I::TextUnformatted("<c=#8>Armor Display Payload</c>");
                        if (I::Button(ICON_FA_PASTE "##ArmorDisplay"))
                            if ((Import.ArmorDisplay.Success = ImportArmorDisplay(Import.ArmorDisplay.Input = I::GetClipboardText())))
                                UpdateComposite();
                        I::SameLine(0, 0);
                        I::SetNextItemWidth(-FLT_MIN);
                        if (scoped::WithColorVar(ImGuiCol_Text, Import.ArmorDisplay.Success ? I::GetColorU32(ImGuiCol_Text) : 0xFF0000FF))
                        if (I::InputTextWithHint("##ArmorDisplay", "AAA;AAA;AAA;pose", &Import.ArmorDisplay.Input, ImGuiInputTextFlags_AutoSelectAll) || I::IsItemDeactivatedAfterEdit())
                            if ((Import.ArmorDisplay.Success = ImportArmorDisplay(Import.ArmorDisplay.Input)))
                                UpdateComposite();
                    }
                }
            }
            if (scoped::TabItem("Export"))
            {
                I::PopStyleVar();
                onExportTab = true;
                if (scoped::Child("Container", { }, ImGuiChildFlags_Borders | ImGuiChildFlags_FrameStyle | ImGuiChildFlags_AutoResizeY))
                {
                    if (scoped::WithStyleVar(ImGuiStyleVar_CellPadding, ImVec2(2, 0)))
                    if (scoped::Table("Export", 2, ImGuiTableFlags_NoSavedSettings, { -FLT_MIN, 0 }))
                    {
                        I::TableSetupColumn("Fashion", ImGuiTableColumnFlags_WidthStretch);
                        I::TableSetupColumn("ArmorDisplay", ImGuiTableColumnFlags_WidthStretch);
                        I::TableNextRow();

                        I::TableNextColumn();
                        I::AlignTextToFramePadding();
                        if (scoped::WithStyleVarY(ImGuiStyleVar_ItemSpacing, 0))
                            I::TextUnformatted("<c=#8>Fashion Gear DataLink</c>");
                        if (I::Button(Export.Fashion.Issues.empty() ? ICON_FA_COPY "##Fashion" : "<c=#FF0>" ICON_FA_COPY "</c>##Fashion"))
                            I::SetClipboardText(Export.Fashion.Output.c_str());
                        if (!Export.Fashion.Issues.empty())
                            I::SetItemTooltip("%s", Export.Fashion.Issues.c_str());
                        I::SameLine(0, 0);
                        I::SetNextItemWidth(-FLT_MIN);
                        I::InputTextReadOnly("##Fashion", Export.Fashion.Output, ImGuiInputTextFlags_AutoSelectAll);

                        I::TableNextColumn();
                        I::AlignTextToFramePadding();
                        if (scoped::WithStyleVarY(ImGuiStyleVar_ItemSpacing, 0))
                            I::TextUnformatted("<c=#8>Armor Display Payload</c>");
                        if (I::Button(Export.ArmorDisplay.Issues.empty() ? ICON_FA_COPY "##ArmorDisplay" : "<c=#FF0>" ICON_FA_COPY "</c>##ArmorDisplay"))
                            I::SetClipboardText(Export.ArmorDisplay.Output.c_str());
                        if (!Export.ArmorDisplay.Issues.empty())
                            I::SetItemTooltip("%s", Export.ArmorDisplay.Issues.c_str());
                        I::SameLine(0, 0);
                        I::SetNextItemWidth(-FLT_MIN);
                        I::InputTextReadOnly("##ArmorDisplay", Export.ArmorDisplay.Output, ImGuiInputTextFlags_AutoSelectAll);
                    }
                }
            }
            if (scoped::TabItem("Preset"))
            {
                I::PopStyleVar();

                if (scoped::Child("Container", { }, ImGuiChildFlags_Borders | ImGuiChildFlags_FrameStyle | ImGuiChildFlags_AutoResizeY))
                {
                    auto preset = Utils::Container::Find(Config.Presets, Preset.Name);

                    auto const oldItemSpacingY = I::GetStyle().ItemSpacing.y;
                    if (scoped::WithStyleVarY(ImGuiStyleVar_ItemSpacing, 0))
                    if (scoped::TableDockRight("Preset"))
                    if (scoped::WithStyleVarY(ImGuiStyleVar_ItemSpacing, oldItemSpacingY))
                    {
                        I::TableNextColumn();
                        I::SetNextItemWidth(-FLT_MIN);
                        Controls::FilteredComboBox("##Presets", Preset.Name, Config.Presets | std::views::keys, {
                            .Input = &Preset.Name,
                        });

                        preset = Utils::Container::Find(Config.Presets, Preset.Name);

                        I::TableNextColumn();
                        I::SameLine();
                        if (scoped::Disabled(Preset.Name.empty()))
                        if (I::Button(preset ? "<c=#F80>" ICON_FA_FLOPPY_DISK " Save</c>" : ICON_FA_FLOPPY_DISK " Save"))
                            SavePreset(Config.Presets[Preset.Name]);
                        if (preset)
                            I::SetItemTooltip("Will overwrite existing preset!");

                        I::SameLine();
                        if (scoped::Disabled(!preset))
                        if (I::Button(ICON_FA_TRASH))
                        {
                            if (Config.DefaultLoadPresetName == Preset.Name)
                                Config.DefaultLoadPresetName.clear();
                            Config.Presets.erase(Preset.Name);
                            Preset.Name.clear();
                            preset = nullptr;
                        }
                        I::SetItemTooltip("Delete the saved preset");
                    }

                    if (scoped::Disabled(!preset))
                    if (I::Button(ICON_FA_FOLDER_OPEN " Load"))
                        LoadPreset(*preset, true, true);

                    I::SameLine();
                    if (scoped::Disabled(!preset))
                    if (I::Button(ICON_FA_USER " Appearance Only"))
                        LoadPreset(*preset, true, false);

                    I::SameLine();
                    if (scoped::Disabled(!preset))
                    if (I::Button(ICON_FA_SHIRT " Armor Only"))
                        LoadPreset(*preset, false, true);
                }
            }

            I::TabItemSpacing("SettingsPadding", ImGuiTabItemFlags_Trailing, I::GetFrameHeight());
        }

        if (I::Checkbox("Cinematic Quality", &Cinematic))
            UpdateComposite();
        if (scoped::ItemTooltip())
            if (scoped::WithTextWrapPos(450))
                I::TextUnformatted("Selects \"cinematic\" permutation token, resulting in some meshes using dedicated textures with 2x resolution instead of the composite texture.");
        I::SameLine();
        if (I::Checkbox("Grid", &Grid))
            UpdateGrid();
        I::SameLine();
        if (I::Checkbox("Skeleton", &Skeleton))
            UpdateSkeleton();

        ImVec2 popupPos;
        auto colorButtonDragDrop = [this](Component& component, uint32 channel, Data::Content::ContentObject const& colorPaletteDef, uint32 materialType = 1)
        {
            auto& componentColor = component.Colors.Channels[channel];
            static constexpr auto payloadType = "CompositeComponentColor";
            if (scoped::DragDropSource(ImGuiDragDropFlags_None))
            {
                ImGui::SetDragDropPayload(payloadType, &componentColor, sizeof(Data::Composite::Composite::ComponentColor));

                I::AlignTextToFramePadding();
                DrawColorRect("##Color", colorPaletteDef, componentColor.Color);
                I::SameLine();
                I::TextUnformatted(componentColor.ColorDefDataID ? Utils::Encoding::ToUTF8(Data::Text::FormatStringEmpty(G::Game.Content.GetByDataID(Content::ColorDef, componentColor.ColorDefDataID)->GetDisplayName(Data::Content::QueryPurpose::FieldOnly))).c_str() : "Custom");
            }
            if (scoped::DragDropTarget())
            {
                if (auto const payload = ImGui::AcceptDragDropPayload(payloadType, ImGuiDragDropFlags_AcceptBeforeDelivery); payload && payload->DataSize == sizeof(Data::Composite::Composite::ComponentColor))
                {
                    auto color = *(Data::Composite::Composite::ComponentColor const*)payload->Data;
                    if (color.ColorDefDataID)
                        color = { color.ColorDefDataID, materialType };

                    if (payload->IsDelivery())
                    {
                        componentColor = color;
                        UpdateComposite();
                    }
                    else if (payload->IsPreview())
                    {
                        if (!PreviewColorsDragDrop || PreviewColorsDragDrop->first.first == &component && PreviewColorsDragDrop->first.second == channel && PreviewColorsDragDrop->second.Channels[channel] != color)
                        {
                            PreviewColorsDragDrop = { { &component, channel }, component.Colors };
                            PreviewColorsDragDrop->second.Channels[channel] = color;
                            UpdateComposite();
                        }
                    }
                }
            }
            else
            {
                if (PreviewColorsDragDrop && PreviewColorsDragDrop->first.first == &component && PreviewColorsDragDrop->first.second == channel)
                {
                    PreviewColorsDragDrop.reset();
                    UpdateComposite();
                }
            }
        };
        auto colorButton = [this, onExportTab, &popupPos, &colorButtonDragDrop](std::wstring_view colorPaletteFullName, Component& component, uint32 channel = 0)
        {
            if (scoped::WithID(&component))
            if (scoped::WithID(channel))
            {
                if (auto const colorPaletteDefs = G::Game.Content.GetByFullName(Data::Content::MangleFullName(colorPaletteFullName)))
                {
                    auto const editingThisColor = EditedComponent == &component && EditedColorChannel == channel && I::IsPopupOpen(ColorPopup.ID, 0);
                    auto const colorNotExported = onExportTab && !component.Colors.Channels[channel].ColorDefDataID;
                    auto const open = DrawColorButton(editingThisColor ? ICON_FA_PENCIL "##Color" : colorNotExported ? ICON_FA_XMARK "##Color" : "##Color", *colorPaletteDefs->front(), component.Colors.Channels[channel].Color, false, colorNotExported);
                    if (&component == &SkinColor || &component == &SkinPatternColor)
                        popupPos = I::LastRect().GetBL();
                    colorButtonDragDrop(component, channel, *colorPaletteDefs->front());
                    I::SetItemTooltip("%s\n<c=#4>Drag to copy</c>",
                        component.Colors.Channels[channel].ColorDefDataID ? Utils::Encoding::ToUTF8(Data::Text::FormatStringEmpty(G::Game.Content.GetByDataID(Content::ColorDef, component.Colors.Channels[channel].ColorDefDataID)->GetDisplayName(Data::Content::QueryPurpose::FieldOnly))).c_str() : "Custom");
                    if (open)
                        OpenColorPopup(component, channel, *colorPaletteDefs->front(), popupPos);
                    if (colorNotExported)
                        I::SetItemTooltip("This custom color won't be exported, as it doesn't have an associated ColorDef.");
                }
            }
        };
        if (scoped::WithStyleVar(ImGuiStyleVar_CellPadding, ImVec2(2, 0)))
        if (scoped::Table("Colors", 2, ImGuiTableFlags_NoSavedSettings, { -FLT_MIN, 0 }))
        {
            I::TableSetupColumn("1", ImGuiTableColumnFlags_WidthStretch);
            I::TableSetupColumn("2", ImGuiTableColumnFlags_WidthStretch);
            I::TableNextRow();

            auto& raceData = Composite.GetRaceData();

            I::TableNextColumn();
            I::AlignTextToFramePadding();
            if (scoped::WithStyleVarY(ImGuiStyleVar_ItemSpacing, 0))
                I::TextUnformatted("<c=#8>Skin Style</c>");
            colorButton(raceData["skinColorPalette"], SkinColor);
            I::SameLine(0, 0);
            I::SetNextItemWidth(-FLT_MIN);
            if (auto const count = Composite.GetSkinStyleCount())
            {
                if (I::SliderInt("##SkinStyle", (int*)&SkinStyle, 0, count - 1))
                    UpdateComposite();
            }
            else
                I::Dummy(I::CalcItemSize({ }, I::CalcItemWidth(), I::GetFrameHeight()));

            I::TableNextColumn();
            I::AlignTextToFramePadding();
            if (scoped::WithStyleVarY(ImGuiStyleVar_ItemSpacing, 0))
                I::TextUnformatted("<c=#8>Bone Scale</c>");
            I::SetNextItemWidth(-FLT_MIN);
            std::vector<Data::Composite::BoneScale const*> items { nullptr };
            items.append_range(raceData.BoneScales | std::views::transform(proj::addressof));
            items.append_range(G::Game.Composite.GetBoneScales() | std::views::transform(proj::addressof));
            if (Controls::FilteredComboBox("##BoneScale", BoneScale, items,
            {
                .Formatter = [](Data::Composite::BoneScale const* boneScale) { return boneScale ? (boneScale->Name.empty() ? std::format("#{}", boneScale->GetArrayIndex()) : Utils::Encoding::ToUTF8(boneScale->Name)) : "<none>"; },
            }))
                UpdateBoneScale();

            I::TableNextRow();
            I::TableNextColumn();
            I::AlignTextToFramePadding();
            if (scoped::WithStyleVarY(ImGuiStyleVar_ItemSpacing, 0))
                I::TextUnformatted("<c=#8>Skin Pattern</c>");
            colorButton(raceData["skinPatternPalette"], SkinPatternColor);
            I::SameLine(0, 0);
            I::SetNextItemWidth(-FLT_MIN);
            if (auto const count = Composite.GetSkinPatternCount())
            {
                if (I::SliderInt("##SkinPattern", (int*)&SkinPattern, 0, count))
                    UpdateComposite();
            }
            else
                I::Dummy(I::CalcItemSize({ }, I::CalcItemWidth(), I::GetFrameHeight()));

            I::TableNextColumn();
            if (scoped::Group())
            {
                I::AlignTextToFramePadding();
                if (scoped::WithStyleVarY(ImGuiStyleVar_ItemSpacing, 0))
                    I::TextUnformatted("<c=#8>Hair</c>");
                colorButton(raceData["hairColorPalette"], HairColor);
                I::SameLine(0, 0);
                colorButton(Race == Race::Sylvari ? L"Gw2.Common.Color.Dye Set Sylvari HairMask2" : L"Gw2.Common.Color.Dye Set Accessories", HairColor, 1);
            }
            I::SameLine();
            if (scoped::Group())
            {
                I::AlignTextToFramePadding();
                if (scoped::WithStyleVarY(ImGuiStyleVar_ItemSpacing, 0))
                    I::TextUnformatted("<c=#8>Eyes</c>");
                colorButton(raceData["eyeColorPalette"], EyeColor);
            }
            I::SameLine();
            if (scoped::Group())
            {
                I::AlignTextToFramePadding();
                if (scoped::WithStyleVarY(ImGuiStyleVar_ItemSpacing, 0))
                    I::TextUnformatted("<c=#8>Scale</c>");
                I::SetNextItemWidth(-FLT_MIN);
                if (I::SliderFloat("##Scale", &Scale, 0.9f, 1.1f))
                    UpdateBoneScale();
            }
        }

        if (scoped::WithStyleVar(ImGuiStyleVar_CellPadding, ImVec2(2, 0)))
        if (scoped::Table("##List", 4, ImGuiTableFlags_NoSavedSettings, { -FLT_MIN, 0 }))
        {
            I::TableSetupColumn("Component", ImGuiTableColumnFlags_WidthFixed);
            I::TableSetupColumn("##Clear", ImGuiTableColumnFlags_WidthFixed);
            I::TableSetupColumn("Token", ImGuiTableColumnFlags_WidthStretch);
            I::TableSetupColumn("Colors", ImGuiTableColumnFlags_WidthFixed, I::GetFrameHeight() * 4);
            I::TableSetupScrollFreeze(0, 1);
            I::TableHeadersRow();

            for (auto const [type, name] : magic_enum::enum_entries<Data::Composite::ComponentType>())
            {
                scoped::WithID(std::to_underlying(type));
                I::TableNextRow();

                auto const& compositeComponent = Composite.GetComponent(type);
                auto& component = Components[type];
                auto const editingThisComponent = EditedComponent == &component && I::IsPopupOpen(ComponentPopup.ID, 0);
                auto const failedToApplyComponent = (PreviewComponent && PreviewComponent->first == &component ? PreviewComponent->second : component.CompositeToken) != compositeComponent.CompositeToken;
                auto const componentNotExported = onExportTab && !component.SkinDef;

                I::TableNextColumn();
                if (I::Selectable("##Component", false, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap | ImGuiSelectableFlags_NoPadWithHalfSpacing, { 0, I::GetFrameHeight() }))
                    OpenComponentPopup(component, I::LastRect().GetBL(), type);
                popupPos = I::LastRect().GetBL();
                I::SameLine(0, 0);
                I::AlignTextToFramePadding();
                if (scoped::Font(12))
                    I::Text("<c=#4>%s</c>", name.data());

                I::TableNextColumn();
                if (component.CompositeToken || editingThisComponent)
                {
                    if (I::Button(editingThisComponent ? ICON_FA_PENCIL : "<c=#F00>" ICON_FA_XMARK "</c>"))
                    {
                        component = { };
                        UpdateComposite();
                    }
                }

                I::TableNextColumn();
                if (scoped::TableDockRight("TokenSkinDef"))
                {
                    I::TableNextColumn();
                    I::AlignTextToFramePadding();
                    I::Text(failedToApplyComponent ? "<c=#FF0>" ICON_FA_TRIANGLE_EXCLAMATION " %s</c>" : componentNotExported ? "<c=#4>%s</c>" : "%s", component.CompositeToken.GetString().data());
                    if (failedToApplyComponent)
                        I::SetItemTooltip("Failed to apply component.\nIt might be not usable on this race/sex.");
                    else if (componentNotExported)
                        I::SetItemTooltip("This component won't be exported, as it doesn't have an associated SkinDef.");

                    I::TableNextColumn();
                    if (component.ItemDef)
                        Controls::ContentButton(component.ItemDef, &component.ItemDef, { .HideContentType = true, .HideContentName = true });
                    else if (component.SkinDef)
                        Controls::ContentButton(component.SkinDef, &component.SkinDef, { .HideContentType = true, .HideContentName = true });
                }

                I::TableNextColumn();
                if (Data::Composite::ComponentColorTypeByType[type] != Data::Composite::ComponentColorType::None)
                {
                    if (auto const dyes = G::Game.Content.GetByGUID("DC5AE3F8-0D44-4202-9751-2C55D97F9FEF"))
                    {
                        for (uint32 channel = 0; channel < 4; ++channel)
                        {
                            scoped::WithID(channel);
                            if (channel)
                                I::SameLine(0, 0);

                            Data::Composite::FileData const* fileData = component.CompositeToken ? Composite.GetRaceData().GetFileData(component.CompositeToken) : nullptr;
                            if (fileData && fileData->HasColorChannel(channel))
                            {
                                auto const editingThisColor = EditedComponent == &component && EditedColorChannel == channel && I::IsPopupOpen(ColorPopup.ID, 0);
                                auto const colorNotExported = onExportTab && !component.Colors.Channels[channel].ColorDefDataID;
                                if (DrawColorButton(editingThisColor ? ICON_FA_PENCIL "##Color" : colorNotExported ? ICON_FA_XMARK "##Color" : "##Color", *dyes, component.Colors.Channels[channel].Color, false, colorNotExported))
                                    OpenColorPopup(component, channel, *dyes, popupPos);
                                colorButtonDragDrop(component, channel, *dyes, fileData->GetColorChannelMaterialType(channel));
                                I::SetItemTooltip("%s\n<c=#8>Slot Material:</c> %s\n<c=#4>Drag to copy</c>",
                                    component.Colors.Channels[channel].ColorDefDataID ? Utils::Encoding::ToUTF8(Data::Text::FormatStringEmpty(G::Game.Content.GetByDataID(Content::ColorDef, component.Colors.Channels[channel].ColorDefDataID)->GetDisplayName(Data::Content::QueryPurpose::FieldOnly))).c_str() : "Custom",
                                    Data::Content::TypeInfo::FindEnumName("MaterialType", fileData->GetColorChannelMaterialType(channel)).value_or("???").data());
                                if (colorNotExported)
                                    I::SetItemTooltip("This custom color won't be exported, as it doesn't have an associated ColorDef.");
                            }
                            else
                                I::Dummy(I::GetFrameSquare());
                        }
                    }
                }
            }
        }

        if (I::Button(ICON_FA_PLUS " Add Component", { -FLT_MIN, 0 }))
        {
            PendingComponent = { };
            OpenComponentPopup(PendingComponent, I::LastRect().GetBL());
        }

        DrawComponentPopup();
        DrawColorPopup();
    }

    I::SameLine(0, 0);
    if (scoped::Child("TabsContainer"))
    if (scoped::TabBar("Tabs"))
    {
        I::PushStyleVarY(ImGuiStyleVar_ItemSpacing, 0);
        if (scoped::TabItem(ICON_FA_CUBE " Model"))
        {
            I::PopStyleVar();
            Model.Draw({ .UI = true });
        }

        auto drawTexture = [](Data::Texture::Texture const* texture, TextureOptions& options)
        {
            if (scoped::Child("Bar", { }, ImGuiChildFlags_Borders | ImGuiChildFlags_FrameStyle | ImGuiChildFlags_AutoResizeY))
            {
                I::GetCurrentWindow()->DC.LayoutType = ImGuiLayoutType_Horizontal;
                I::Checkbox("Alpha", &options.Alpha);
                I::Checkbox("Fit", &options.Fit);
                I::Separator();
                I::TextUnformatted("Blit Rects");
                std::vector<Data::Composite::BlitRectSet const*> items { nullptr };
                items.append_range(G::Game.Composite.GetBlitRects() | std::views::transform(proj::addressof));
                I::SetNextItemWidth(150);
                if (Controls::FilteredComboBox("##BlitRectSet", options.BlitRectSet, items,
                {
                    .Formatter = [](Data::Composite::BlitRectSet const* value) { return value ? Utils::Encoding::ToUTF8(value->Name) : "<none>"; },
                }))
                    options.HiddenBlitRects.clear();
                if (options.BlitRectSet)
                {
                    options.HighlightedBlitRect = nullptr;
                    for (auto const& [index, rect] : options.BlitRectSet->Rects | std::views::enumerate)
                    {
                        if (index)
                            I::SameLine(0, 0);

                        auto checked = !options.HiddenBlitRects.contains(&rect);
                        if (I::CheckboxButton(std::to_string(index).c_str(), checked, std::format("Rect #{}\nMin: {}, {}\nMax: {}, {}\nSize: {}, {}", index, rect.Min.x, rect.Min.y, rect.Max.x, rect.Max.y, rect.Max.x - rect.Min.x, rect.Max.y - rect.Min.y).c_str()))
                        {
                            if (checked)
                                options.HiddenBlitRects.erase(&rect);
                            else
                                options.HiddenBlitRects.emplace(&rect);
                        }
                        if (I::IsItemHovered())
                            options.HighlightedBlitRect = &rect;
                    }
                }

                I::PushStyleVarY(ImGuiStyleVar_ItemSpacing, 0);
            }
            I::PopStyleVar();

            if (scoped::Child("Scroll", { }, ImGuiChildFlags_Borders | ImGuiChildFlags_FrameStyle, ImGuiWindowFlags_HorizontalScrollbar))
            {
                if (texture)
                {
                    ImVec2 size { (float)texture->Width, (float)texture->Height };
                    auto const space = I::GetContentRegionAvail();
                    auto const scale = options.Fit ? std::clamp(std::min(space.x / size.x, space.y / size.y), 0.0f, 1.0f) : 1.0f;
                    size *= scale;

                    if (!options.Alpha)
                    {
                        static auto shader = ImGui_ImplDX11_CompilePixelShader(R"(
struct PS_INPUT
{
    float4 pos : SV_POSITION;
    float4 col : COLOR0;
    float2 uv  : TEXCOORD0;
};
sampler sampler0;
Texture2D texture0;

float4 main(PS_INPUT input) : SV_Target
{
    return float4(input.col.rgb * texture0.Sample(sampler0, input.uv).rgb, 1);
}
)");
                        I::GetWindowDrawList()->AddCallback([](ImDrawList const* parent_list, ImDrawCmd const* cmd)
                        {
                            ImGui_ImplDX11_SetPixelShader(shader);
                        }, nullptr);
                    }

                    if (scoped::WithCursorOffset(0, 0))
                        I::Image(texture->Handle, size);

                    if (!options.Alpha)
                        I::GetWindowDrawList()->AddCallback(ImDrawCallback_ResetRenderState, nullptr);

                    if (options.BlitRectSet)
                    {
                        auto const pos = I::GetCursorScreenPos();
                        static constexpr ImU32 colors[] { 0xE0E0FF, 0xE0FFE0, 0xFFE0E0, 0xFFD0D0, 0xD0FFD0, 0xD0D0FF, 0xF8B8D0, 0xD8D8F8, 0xD0F8E0, 0xF0E0D0, 0xE8D0F0, 0xD0F0E8, 0xFFA0FF, 0xFFFFA0, 0xFFA0A0, 0xA0FFA0, 0xA0A0FF, 0xA0FFFF, 0xFFE4B5, 0xE0FFFF, 0xF0FFF0, 0xF5F5DC, 0xFFF5EE, 0xF5FFFA, 0xF0F8FF, 0xE6E6FA, 0xFFC0CB, 0xDDA0DD, 0xB0E0E6, 0xADD8E6 };
                        for (auto const& [index, rect] : options.BlitRectSet->Rects | std::views::enumerate)
                        {
                            if (options.HiddenBlitRects.contains(&rect))
                                continue;

                            auto const color = colors[index] | (!options.HighlightedBlitRect || options.HighlightedBlitRect == &rect ? 0xFF000000 : 0x40000000);

                            I::GetWindowDrawList()->AddRect(pos + ImVec2(rect.Min.x, rect.Min.y) * scale, pos + ImVec2(rect.Max.x, rect.Max.y) * scale, color);

                            auto itr = std::ranges::upper_bound(options.BlitRectSet->RectIndex, index);
                            if (itr != options.BlitRectSet->RectIndex.begin())
                                --itr;

                            std::string text = itr != options.BlitRectSet->RectIndex.end()
                                ? std::format("{} [{}]", index, std::ranges::distance(options.BlitRectSet->RectIndex.begin(), itr))
                                : std::format("{}", index);
                            I::GetWindowDrawList()->AddText(pos + ImVec2(rect.Min.x, rect.Min.y) * scale, color, text.c_str());
                        }
                    }
                }
            }
        };

        if (scoped::TabItem(ICON_FA_IMAGE " Base Texture"))
        {
            I::PopStyleVar();
            drawTexture(Composite.GetBaseTexture(), TextureBase);
        }
        if (scoped::TabItem(ICON_FA_IMAGE " Normal Texture"))
        {
            I::PopStyleVar();
            drawTexture(Composite.GetNormalTexture(), TextureNormal);
        }
    }

    if (BoneScalingTranslateRotate != Config.BoneScalingTranslateRotate)
    {
        BoneScalingTranslateRotate = Config.BoneScalingTranslateRotate;
        UpdateBoneScale();
    }
}

void CompositeViewer::Clear(bool initDefault, bool initHead)
{
    Race = Config.DefaultPlayableRace;
    Sex = Config.DefaultPlayableSex;
    CharCreateLoadout = nullptr;
    RaceData = nullptr;
    Variant = nullptr;
    BoneScale = nullptr;
    Scale = 1.0f;
    SkinStyle = 0;
    SkinPattern = 0;
    Components = { };
    SkinColor = { };
    SkinPatternColor = { };
    EyeColor = { };
    HairColor = { };

    if (initDefault)
    {
        switch (Config.Default)
        {
            using Defaults = User::Config::UI::Viewers::CompositeViewer::Defaults;
            case Defaults::Playable:
                Race = Config.DefaultPlayableRace;
                Sex = Config.DefaultPlayableSex;
                Composite.SetRaceSex(Race, Sex);
                break;
            case Defaults::ImportFashion:
                Race = Config.DefaultImportFashionRace;
                Sex = Config.DefaultImportFashionSex;
                Composite.SetRaceSex(Race, Sex);
                ImportFashion(Config.DefaultImportFashionDataLink);
                break;
            case Defaults::ImportArmorDisplay:
                ImportArmorDisplay(Config.DefaultImportArmorDisplay);
                break;
            case Defaults::LoadPreset:
                if (auto const preset = Utils::Container::Find(Config.Presets, Config.DefaultLoadPresetName))
                {
                    Preset.Name = Config.DefaultLoadPresetName;
                    LoadPreset(*preset, true, true);
                }
                break;
        }
        if (!Composite.GetRaceData())
            Composite.SetRaceSex({ }, { });
    }

    if (initHead)
    {
        using enum Data::Composite::ComponentType;
        auto setDefault = [](Component& component, Data::Pack::Layout::Traversal::FieldIterator const& field)
        {
            if (!component.CompositeToken && !field.IsArrayEmpty())
                component.CompositeToken = (Token64)field[0];
        };
        auto const& raceData = Composite.GetRaceData();
        setDefault(Components[HeadHorns], raceData["ears[]"]);
        setDefault(Components[HeadFace], raceData["faces[]"]);
        setDefault(Components[HeadHair], raceData["hairStyles[]"]);
    }
}
void CompositeViewer::RecreateComposite()
{
    BoneScale = nullptr;
    Scale = 1.0f;
    SkinStyle = 0;
    SkinPattern = 0;
    if (RaceData)
    {
        Race = Race::Max;
        Sex = Sex::Max;
        CharCreateLoadout = nullptr;
        for (auto const race : magic_enum::enum_values<GW2Viewer::Race>())
            for (auto const sex : magic_enum::enum_values<GW2Viewer::Sex>())
                if (RaceData == &G::Game.Composite.GetRaceSexData(race, sex))
                    std::tie(Race, Sex) = std::tie(race, sex);
        Composite.SetRaceToken((*RaceData)["nameToken"]);
        if (Variant)
        {
            if (int32 const boneScaleIndex = (*Variant)["boneScaleIndex"]; boneScaleIndex >= 0)
                BoneScale = &G::Game.Composite.GetBoneScale(boneScaleIndex);
            SkinStyle = (*Variant)["skinStyle"];
            SkinPattern = (*Variant)["skinIndex"];
            SkinColor.Colors.Channels[0].Color = Variant->GetSkinColor();
            SkinPatternColor.Colors.Channels[0].Color = Variant->GetPatternColor();
            EyeColor.Colors.Channels[0].Color = Variant->GetEyeColor();
            HairColor.Colors.Channels[0].Color = Variant->GetHairColor();
            HairColor.Colors.Channels[1].Color = Variant->GetHairColor2();
            for (auto& component : Components)
                component = { };
            for (auto const& variantComponent : Variant->GetComponents())
            {
                if (auto const fileData = RaceData->GetFileData(variantComponent.NameToken))
                {
                    auto& component = Components[fileData->GetType()];
                    component.CompositeToken = variantComponent.NameToken;
                    for (auto const& [index, color] : variantComponent.Colors | std::views::enumerate)
                        component.Colors.Channels[index].Color = color;
                }
                else
                {
                    G::Notifications.AddTimed(5s, {
                        .Type = Notification::Types::Error,
                        .Text = std::format("FileData for variant component {} not found", variantComponent.NameToken.GetString().data()),
                    });
                }
            }
        }
    }
    else
    {
        if (Race == Race::Max)
            Race = Config.DefaultPlayableRace;
        if (Sex == Sex::Max)
            Sex = Config.DefaultPlayableSex;
        Composite.SetRaceSex(Race, Sex);
        if (CharCreateLoadout)
            ImportCharCreateLoadout(*CharCreateLoadout);
    }
    PendingComponent = { };
    UpdateComposite();
}
void CompositeViewer::UpdateComposite()
{
    Composite.ClearAllComponents();
    Composite.SetSkinStyle(SkinStyle);
    Composite.SetSkinPattern(SkinPattern);
    Composite.SetSkinColor(GetDisplayedComponentColors(SkinColor).Channels[0]);
    Composite.SetPatternColor(GetDisplayedComponentColors(SkinPatternColor).Channels[0]);
    Composite.SetEyeColor(GetDisplayedComponentColors(EyeColor).Channels[0]);
    Composite.SetHairColor1(GetDisplayedComponentColors(HairColor).Channels[0]);
    Composite.SetHairColor2(GetDisplayedComponentColors(HairColor).Channels[1]);
    Composite.AddSkinComponents();
    if (Composite.GetSkinStyleCount()) // For races that don't have properly defined skin styles - let the user manually change them
    {
        Components[Data::Composite::ComponentType::BodyChest].CompositeToken = Composite.GetComponent(Data::Composite::ComponentType::BodyChest).CompositeToken;
        Components[Data::Composite::ComponentType::BodyFeet ].CompositeToken = Composite.GetComponent(Data::Composite::ComponentType::BodyFeet ).CompositeToken;
        Components[Data::Composite::ComponentType::BodyHands].CompositeToken = Composite.GetComponent(Data::Composite::ComponentType::BodyHands).CompositeToken;
        Components[Data::Composite::ComponentType::BodyLegs ].CompositeToken = Composite.GetComponent(Data::Composite::ComponentType::BodyLegs ).CompositeToken;
    }
    for (auto const& component : Components)
        if (auto compositeToken = GetDisplayedComponentToken(component))
            if (Composite.AddComponent(compositeToken))
                Composite.SetComponentColors(compositeToken, GetDisplayedComponentColors(component));

    Composite.ApplyAsync();
    UpdateExport();
}
void CompositeViewer::UpdateBoneScale()
{
    if (!Model.Scene)
        return;

    for (auto const sceneSkeleton : Model.SkeletonsByFileID | std::views::values)
    {
        sceneSkeleton->ResetBoneScale();
        if (auto const root = sceneSkeleton->FindBoneByToken("root"))
            root->AddBoneScale(Vector3::One, Vector3::Zero, Vector3::One * Scale, false);

        if (!BoneScale)
            continue;

        enum class BoneScaleFlags : byte
        {
            IsolateScale = 0x1,
            Symmetrical = 0x2,
            HasRotation = 0x4,
            HasScale = 0x8,
            HasTranslation = 0x10,
            AllowNegativeTranslation = 0x20,
        };
        struct BoneScaleParam
        {
            BoneScaleFlags Flags;
            Vector3 Translate = Vector3::One;
            Vector3 Rotate = Vector3::Zero;
            Vector3 Scale = Vector3::One;
        };
        std::unordered_map<Token64, BoneScaleParam> params;
        for (auto const region : (*BoneScale)["BodyRegion"])
        {
            if (float value = region["value"]; std::abs(value) >= 0.000001f)
            {
                for (auto const bone : region["Bone"])
                {
                    auto const flags = (BoneScaleFlags)(byte)bone["flags"];

                    if (value >= 0)
                        value *= (float)bone["max"];
                    else
                        value *= std::abs((float)bone["min"]);

                    if (std::abs(value) >= 0.000001f)
                    {
                        auto& param = params.try_emplace(bone["name"], flags & (BoneScaleFlags::IsolateScale | BoneScaleFlags::Symmetrical)).first->second;
                        if (Vector3 const rotate = bone["rotate"]; std::abs(rotate.x) > 0.000001f || std::abs(rotate.y) > 0.000001f || std::abs(rotate.z) > 0.000001f)
                        {
                            param.Flags |= BoneScaleFlags::HasRotation;
                            param.Rotate += rotate * value;
                            param.Rotate.Clamp(Vector3(-180.0f), Vector3(180.0f));
                        }
                        if (Vector3 const scale = bone["scale"]; std::abs(scale.x) > 0.000001f || std::abs(scale.y) > 0.000001f || std::abs(scale.z) > 0.000001f)
                        {
                            param.Flags |= BoneScaleFlags::HasScale;
                            param.Scale *= scale * value + Vector3::One;
                            param.Scale.Clamp(Vector3(0.1f), Vector3(99999.0f));
                        }
                        if (Vector3 const translate = bone["translate"]; std::abs(translate.x) > 0.000001f || std::abs(translate.y) > 0.000001f || std::abs(translate.z) > 0.000001f)
                        {
                            param.Flags |= BoneScaleFlags::HasTranslation;
                            param.Translate *= translate * value + Vector3::One;
                            if (flags & BoneScaleFlags::AllowNegativeTranslation)
                            {
                                param.Translate.x = std::copysign(std::max(std::abs(param.Translate.x), 0.1f), param.Translate.x);
                                param.Translate.y = std::copysign(std::max(std::abs(param.Translate.y), 0.1f), param.Translate.y);
                                param.Translate.z = std::copysign(std::max(std::abs(param.Translate.z), 0.1f), param.Translate.z);
                            }
                            else
                                param.Translate.Clamp(Vector3(0.1f), Vector3(99999.0f));
                        }
                    }
                }
            }
        }
        auto setBoneSize = [sceneSkeleton](Token64 name, BoneScaleParam const& param)
        {
            if (auto const sceneBone = sceneSkeleton->FindBoneByToken(name))
                sceneBone->AddBoneScale(param.Translate, param.Rotate, param.Scale, param.Flags & BoneScaleFlags::IsolateScale);
        };
        for (auto& [name, param] : params)
        {
            if (std::abs(param.Rotate.x - 1.0f) < 0.000001f && std::abs(param.Rotate.y - 1.0f) < 0.000001f && std::abs(param.Rotate.z - 1.0f) < 0.000001f) // 1.0f shouldn't be there, this replicates client bug
                param.Flags &= ~BoneScaleFlags::HasRotation;
            if (std::abs(param.Scale.x - 1.0f) < 0.000001f && std::abs(param.Scale.y - 1.0f) < 0.000001f && std::abs(param.Scale.z - 1.0f) < 0.000001f)
                param.Flags &= ~BoneScaleFlags::HasScale;
            if (std::abs(param.Translate.x - 1.0f) < 0.000001f && std::abs(param.Translate.y - 1.0f) < 0.000001f && std::abs(param.Translate.z - 1.0f) < 0.000001f)
                param.Flags &= ~BoneScaleFlags::HasTranslation;

            if (!Config.BoneScalingTranslateRotate)
            {
                param.Translate = Vector3::One;
                param.Rotate = Vector3::Zero;
                param.Flags &= ~(BoneScaleFlags::HasTranslation | BoneScaleFlags::HasRotation);
            }

            if (param.Flags & (BoneScaleFlags::HasRotation | BoneScaleFlags::HasScale | BoneScaleFlags::HasTranslation))
            {
                setBoneSize(name, param);
                if (param.Flags & BoneScaleFlags::Symmetrical)
                {
                    auto nameString = name.GetString();
                    if (nameString.size() > 1)
                    {
                        switch (nameString[nameString.size() - 2])
                        {
                            case 'l':
                                nameString[nameString.size() - 2] = 'r';
                                setBoneSize(Token64::FromString(nameString.data()), param);
                                break;
                            case 'r':
                                nameString[nameString.size() - 2] = 'l';
                                setBoneSize(Token64::FromString(nameString.data()), param);
                                break;
                        }
                    }
                }
            }
        }
    }
}
void CompositeViewer::UpdateGrid()
{
    if (!Model.Scene)
        return;

    for (auto const& object : Model.Scene->GetObjects())
        if (dynamic_cast<Data::Model::Grid*>(object.get()))
            object->GetProperties().Visible = Grid;
}
void CompositeViewer::UpdateSkeleton()
{
    if (!Model.Scene)
        return;

    for (auto const& skeleton : Model.SkeletonsByFileID | std::views::values)
        skeleton->GetProperties().Visible = Skeleton;
}

Token64 CompositeViewer::GetDisplayedComponentToken(Component const& component)
{
    if (PreviewComponent && PreviewComponent->first == &component)
        return PreviewComponent->second;
    return component.CompositeToken;
}
Data::Composite::Composite::ComponentColors const& CompositeViewer::GetDisplayedComponentColors(Component const& component)
{
    if (PreviewColors && PreviewColors->first == &component)
        return PreviewColors->second;
    if (PreviewColorsDragDrop && PreviewColorsDragDrop->first.first == &component)
        return PreviewColorsDragDrop->second;
    return component.Colors;
}

void AddSkinDef(CompositeViewer& viewer, Data::Content::ContentObject const* skinDef, auto const& colors)
{
    if (!skinDef)
        return;

    Token64 const compositeToken = (*skinDef)["skinArmor->CompositeToken"];
    if (auto const fileData = viewer.Composite.GetRaceData().GetFileData(compositeToken))
    {
        auto& component = viewer.Components[fileData->GetType()];
        component.CompositeToken = compositeToken;
        component.SkinDef = skinDef;
        for (auto const& [channel, color] : colors | std::views::enumerate)
        {
            if (Data::Content::ContentObject const* colorDef = (*skinDef)[std::format("skinArmor->ColorChannel{}", channel + 1)])
                component.Colors.Channels[channel] = { *colorDef->GetDataID(), fileData->GetColorChannelMaterialType(channel) };
            if (color.DataID)
                component.Colors.Channels[channel] = { color.DataID, fileData->GetColorChannelMaterialType(channel) };
        }
    }
};
bool CompositeViewer::ImportCharCreateLoadout(struct CharCreateLoadout const& loadout)
{
    auto const loadoutProfession = Data::Content::TypeInfo::FindEnumValue("CharProfessionType", loadout.Profession);
    auto const [ArmorChest, ArmorFeet, ArmorHands, ArmorHead, ArmorLegs, ArmorShoulders] = Data::Content::TypeInfo::FindEnumValues("CharEquipSlot", "ArmorChest", "ArmorFeet", "ArmorHands", "ArmorHead", "ArmorLegs", "ArmorShoulders");

    Services::Decorations::ArmorDisplay armorDisplay;

    if (auto const charCreateConfigDefs = G::Game.Content.GetByFullName(Data::Content::MangleFullName(Utils::Encoding::FromUTF8(std::format("Gw2.Common.CharCreateConfig.{}{}", Race, Sex)))); charCreateConfigDefs && charCreateConfigDefs->size() == 1)
    {
        auto const& charCreateConfigDef = *charCreateConfigDefs->front();
        for (Data::Content::ContentObject const& charLoadoutDef : charCreateConfigDef["Loadout->Name"])
        {
            if ((uint32)charLoadoutDef["Profession"] == loadoutProfession && (uint32)charLoadoutDef["Level"] == loadout.Level)
            {
                for (auto const& [index, slot] : charLoadoutDef["Equipment->Slot"] | std::views::enumerate)
                {
                    uint32* target = nullptr;
                    if ((uint32)slot == ArmorChest)
                        target = &armorDisplay.Armor.ArmorChest.DataID;
                    else if ((uint32)slot == ArmorFeet)
                        target = &armorDisplay.Armor.ArmorFeet.DataID;
                    else if ((uint32)slot == ArmorHands)
                        target = &armorDisplay.Armor.ArmorHands.DataID;
                    else if ((uint32)slot == ArmorHead)
                        target = &armorDisplay.Armor.ArmorHead.DataID;
                    else if ((uint32)slot == ArmorLegs)
                        target = &armorDisplay.Armor.ArmorLegs.DataID;
                    else if ((uint32)slot == ArmorShoulders)
                        target = &armorDisplay.Armor.ArmorShoulders.DataID;

                    if (target)
                        if (Data::Content::ContentObject const* itemDef = charLoadoutDef["Equipment->Item"][index])
                            if (Data::Content::ContentObject const* skinDef = (*itemDef)["itemArmor->Skin"])
                                *target = *skinDef->GetDataID();
                }
                break;
            }
        }

        for (auto const& [index, profession] : charCreateConfigDef["Preset->Profession"] | std::views::enumerate)
        {
            if ((uint32)profession == loadoutProfession)
            {
                std::wstring_view const data = (wchar_t const*)charCreateConfigDef["Preset->Data"][index];
                std::wstring appearanceV0, armorColorV0;
                if (Utils::Scan::Into(data, L"appearanceV0='{:[^']}' armorColorV0='{:[^']}'", appearanceV0, armorColorV0))
                {
                    std::vector<byte> appearanceData;
                    std::vector<uint16> armorColor;
                    appearanceData.reserve(sizeof(armorDisplay.AppearanceData));
                    armorColor.reserve(59 * 4);
                    if (Utils::Scan::SeparatedListInto(appearanceV0, appearanceData, L',') && appearanceData.size() == sizeof(armorDisplay.AppearanceData) &&
                        Utils::Scan::SeparatedListInto(armorColorV0, armorColor, L','))
                    {
                        std::ranges::copy(appearanceData, (byte*)&armorDisplay.AppearanceData);
                        if (loadout.Level == 1)
                        {
                            std::ranges::copy_n(armorColor.data() + 4 * *ArmorChest, 4, (uint16*)armorDisplay.Colors.ArmorChest.data());
                            std::ranges::copy_n(armorColor.data() + 4 * *ArmorFeet, 4, (uint16*)armorDisplay.Colors.ArmorFeet.data());
                            std::ranges::copy_n(armorColor.data() + 4 * *ArmorHands, 4, (uint16*)armorDisplay.Colors.ArmorHands.data());
                            std::ranges::copy_n(armorColor.data() + 4 * *ArmorHead, 4, (uint16*)armorDisplay.Colors.ArmorHead.data());
                            std::ranges::copy_n(armorColor.data() + 4 * *ArmorLegs, 4, (uint16*)armorDisplay.Colors.ArmorLegs.data());
                            std::ranges::copy_n(armorColor.data() + 4 * *ArmorShoulders, 4, (uint16*)armorDisplay.Colors.ArmorShoulders.data());
                        }
                    }
                }
            }
        }
    }

    ImportArmorDisplay(G::Services::Decorations.Make(armorDisplay));
    CharCreateLoadout = &loadout;
}
bool CompositeViewer::ImportFashion(std::string_view dataLink)
{
    auto const parsed = G::Services::DataLink.ParseFashionGear(dataLink);
    if (!parsed)
        return false;

    using enum Data::Composite::ComponentType;
    Components[ItemBoots] = { };
    Components[ItemCoat] = { };
    Components[ItemGloves] = { };
    Components[ItemHelm] = { };
    Components[ItemLeggings] = { };
    Components[ItemMasque] = { };
    Components[ItemShoulders] = { };

    auto const& fashion = *parsed;
    if (auto const outfitDef = fashion.Outfit.GetObject(); outfitDef && fashion.Visible.Outfit)
    {
        for (Data::Content::ContentObject const* skinDef : (*outfitDef)["Components->Skin"])
            AddSkinDef(*this, skinDef, fashion.Outfit.Colors);
    }
    else
    {
        std::pair<Services::DataLink::FashionGear::ElementWithColor<Content::SkinDef> const&, bool> elements[]
        {
            { fashion.ArmorChest,     fashion.Visible.ArmorChest     },
            { fashion.ArmorFeet,      fashion.Visible.ArmorFeet      },
            { fashion.ArmorHands,     fashion.Visible.ArmorHands     },
            { fashion.ArmorHead,      fashion.Visible.ArmorHead      },
            { fashion.ArmorLegs,      fashion.Visible.ArmorLegs      },
            { fashion.ArmorShoulders, fashion.Visible.ArmorShoulders },
        };
        for (auto const& [element, visible] : elements)
            if (visible)
                AddSkinDef(*this, element.GetObject(), element.Colors);
    }

    return true;
}
bool CompositeViewer::ImportArmorDisplay(std::string_view payload)
{
    auto const parsed = G::Services::Decorations.ParseArmorDisplay(1, payload);
    if (!parsed)
        return false;

    auto const& armorDisplay = *parsed;
    auto const& appearanceData = armorDisplay.AppearanceData;

    Race = (GW2Viewer::Race)appearanceData.Race;
    Sex = (GW2Viewer::Sex)appearanceData.Sex;
    CharCreateLoadout = nullptr;
    RaceData = nullptr;
    Variant = nullptr;
    BoneScale = nullptr;
    SkinStyle = 0;
    Components = { };
    Composite.SetRaceSex(Race, Sex);
    auto const& raceData = Composite.GetRaceData();

    auto setColor = [](Data::Composite::Composite::ComponentColor& componentColor, byte appearanceDataByte, std::wstring_view colorPaletteFullName)
    {
        if (auto const colorPaletteDefs = G::Game.Content.GetByFullName(Data::Content::MangleFullName(colorPaletteFullName)))
            if (Data::Content::ContentObject const* colorDef = (*colorPaletteDefs->front())["Color->Name"][appearanceDataByte])
                componentColor = { *colorDef->GetDataID(), 1 };
    };
    setColor(SkinColor.Colors.Channels[0], appearanceData.SkinColor, raceData["skinColorPalette"]);
    setColor(SkinPatternColor.Colors.Channels[0], appearanceData.SkinPatternColor, raceData["skinPatternPalette"]);
    setColor(EyeColor.Colors.Channels[0], appearanceData.EyeColor, raceData["eyeColorPalette"]);
    setColor(HairColor.Colors.Channels[0], appearanceData.HairColor, raceData["hairColorPalette"]);
    setColor(HairColor.Colors.Channels[1], appearanceData.HairColorAccessory, Race == Race::Sylvari ? L"Gw2.Common.Color.Dye Set Sylvari HairMask2" : L"Gw2.Common.Color.Dye Set Accessories");

    auto setHead = [this, &raceData](Data::Composite::ComponentType type, byte appearanceDataType, byte appearanceDataVariant, std::string_view field, bool optional = false)
    {
        if (optional && !appearanceDataType--)
            return;
        if (auto const values = raceData[field]; !values.IsArrayEmpty())
            Components[type].CompositeToken = { std::format("{}{:02}", ((Token64)values[appearanceDataType % values.GetArraySize()]).GetString().data(), appearanceDataVariant) };
    };
    using enum Data::Composite::ComponentType;
    setHead(HeadBeard, appearanceData.BeardType, appearanceData.BeardVariant, "beard[]", true);
    setHead(HeadHorns, appearanceData.EarsType,  appearanceData.EarsVariant,  "ears[]");
    setHead(HeadFace,  appearanceData.FaceType,  appearanceData.FaceVariant,  "faces[]");
    setHead(HeadHair,  appearanceData.HairType,  appearanceData.HairVariant,  "hairStyles[]");

    Scale = Utils::Math::Remap((float)appearanceData.Scale, 0.0f, 15.0f, 0.9f, 1.1f);
    SkinPattern = appearanceData.SkinPattern;
    if (auto const charCreateConfigDefs = G::Game.Content.GetByFullName(Data::Content::MangleFullName(Utils::Encoding::FromUTF8(std::format("Gw2.Common.CharCreateConfig.{}{}", Race, Sex)))); charCreateConfigDefs && charCreateConfigDefs->size() == 1)
    {
        auto const& charCreateConfigDef = *charCreateConfigDefs->front();
        for (auto const& [index, bodyIndex] : charCreateConfigDef["BodyVariation->BodyIndex"] | std::views::enumerate)
        {
            if ((uint32)bodyIndex == appearanceData.BodyVariation)
            {
                std::wstring_view const boneScaleName = (wchar_t const*)charCreateConfigDef["BodyVariation->BoneScaleName"][index];
                if (auto const itr = std::ranges::find(raceData.BoneScales, boneScaleName, &Data::Composite::BoneScale::Name); itr != raceData.BoneScales.end())
                    BoneScale = &*itr;
                uint32 const skinAccessoryMaskFile = charCreateConfigDef["BodyVariation->SkinAccessoryMaskFile"][index]; // TODO
                Token64 const skinAccessoryToken = charCreateConfigDef["BodyVariation->SkinAccessoryToken"][index]; // TODO
                SkinStyle = charCreateConfigDef["BodyVariation->TexVariation"][index];
                break;
            }
        }
    }

    std::pair<decltype(Services::Decorations::ArmorDisplay::Armor)::Element const&, decltype(Services::Decorations::ArmorDisplay::Colors)::Element const&> elements[]
    {
        { armorDisplay.Armor.ArmorChest,     armorDisplay.Colors.ArmorChest     },
        { armorDisplay.Armor.ArmorFeet,      armorDisplay.Colors.ArmorFeet      },
        { armorDisplay.Armor.ArmorHands,     armorDisplay.Colors.ArmorHands     },
        { armorDisplay.Armor.ArmorHead,      armorDisplay.Colors.ArmorHead      },
        { armorDisplay.Armor.ArmorLegs,      armorDisplay.Colors.ArmorLegs      },
        { armorDisplay.Armor.ArmorShoulders, armorDisplay.Colors.ArmorShoulders },
    };
    for (auto const& [element, colors] : elements)
        AddSkinDef(*this, element.GetObject(), colors);

    return true;
}

void CompositeViewer::UpdateExport()
{
    Export = { };

    auto const& raceData = Composite.GetRaceData();
    auto& fashion = Export.Fashion.Data;
    auto& armorDisplay = Export.ArmorDisplay.Data;
    auto& appearanceData = armorDisplay.AppearanceData;

    appearanceData.Race = (byte)Race;
    appearanceData.Sex = (byte)Sex;

    auto issue = [this]<typename... Args>(bool fashion, bool armorDisplay, std::format_string<Args...> const format, Args&&... args)
    {
        auto append = [issue = std::format(format, std::forward<Args>(args)...)](std::string& string)
        {
            if (!string.empty())
                string += '\n';
            string += "<c=#FF0>" ICON_FA_TRIANGLE_EXCLAMATION "</c> ";
            string += issue;
        };
        if (fashion)
            append(Export.Fashion.Issues);
        if (armorDisplay)
            append(Export.ArmorDisplay.Issues);
    };

    auto setColor = [&issue](Data::Composite::Composite::ComponentColor const& componentColor, byte& appearanceDataByte, std::wstring_view colorPaletteFullName, std::string_view context)
    {
        if (!componentColor.ColorDefDataID)
            return issue(false, true, "{} custom color won't be exported, as it doesn't have an associated ColorDef.", context);

        if (auto const colorPaletteDefs = G::Game.Content.GetByFullName(Data::Content::MangleFullName(colorPaletteFullName)))
        {
            for (auto const& [index, colorDef] : (*colorPaletteDefs->front())["Color->Name"] | std::views::enumerate)
            {
                if (*((Data::Content::ContentObject const*)colorDef)->GetDataID() == componentColor.ColorDefDataID)
                {
                    appearanceDataByte = index;
                    return;
                }
            }
        }

        issue(false, true, "{} color won't be exported, as it doesn't belong to the expected ColorPaletteDef: {}.", context, Utils::Encoding::ToUTF8(colorPaletteFullName));
    };
    setColor(SkinColor.Colors.Channels[0], appearanceData.SkinColor, raceData["skinColorPalette"], "Skin");
    setColor(SkinPatternColor.Colors.Channels[0], appearanceData.SkinPatternColor, raceData["skinPatternPalette"], "Skin pattern");
    setColor(EyeColor.Colors.Channels[0], appearanceData.EyeColor, raceData["eyeColorPalette"], "Eye");
    setColor(HairColor.Colors.Channels[0], appearanceData.HairColor, raceData["hairColorPalette"], "Hair");
    setColor(HairColor.Colors.Channels[1], appearanceData.HairColorAccessory, Race == Race::Sylvari ? L"Gw2.Common.Color.Dye Set Sylvari HairMask2" : L"Gw2.Common.Color.Dye Set Accessories", "Hair accessory");

    auto setHead = [this, &raceData, &issue](Data::Composite::ComponentType type, byte& appearanceDataType, byte& appearanceDataVariant, std::string_view field, bool optional = false)
    {
        auto const& component = Components[type];
        auto const values = raceData[field];
        if (!values || optional && !component.CompositeToken)
        {
            appearanceDataType = 0;
            appearanceDataVariant = 0;
            return;
        }

        auto const base = component.CompositeToken.GetTokenWithoutNumber();
        for (auto const value : values)
        {
            if ((Token64)value == base)
            {
                appearanceDataType = value.GetArrayIndex() + (optional ? 1 : 0);
                appearanceDataVariant = component.CompositeToken.GetNumber();
                return;
            }
        }

        issue(false, true, "{} component won't be exported, as it can't be found in RaceData.{}.", type, field);
    };
    using enum Data::Composite::ComponentType;
    setHead(HeadBeard, appearanceData.BeardType, appearanceData.BeardVariant, "beard[]", true);
    setHead(HeadHorns, appearanceData.EarsType,  appearanceData.EarsVariant,  "ears[]");
    setHead(HeadFace,  appearanceData.FaceType,  appearanceData.FaceVariant,  "faces[]");
    setHead(HeadHair,  appearanceData.HairType,  appearanceData.HairVariant,  "hairStyles[]");

    appearanceData.Scale = (byte)std::clamp((int32)Utils::Math::Remap(Scale, 0.9f, 1.1f, 0.0f, 16.0f), 0, 15);
    appearanceData.SkinPattern = SkinPattern;
    auto found = false;
    if (auto const charCreateConfigDefs = G::Game.Content.GetByFullName(Data::Content::MangleFullName(Utils::Encoding::FromUTF8(std::format("Gw2.Common.CharCreateConfig.{}{}", Race, Sex)))); charCreateConfigDefs && charCreateConfigDefs->size() == 1)
    {
        auto const& charCreateConfigDef = *charCreateConfigDefs->front();
        for (auto const& [index, texVariation] : charCreateConfigDef["BodyVariation->TexVariation"] | std::views::enumerate)
        {
            if ((uint32)texVariation == SkinStyle)
            {
                if (!BoneScale || (wchar_t const*)charCreateConfigDef["BodyVariation->BoneScaleName"][index] == BoneScale->Name)
                {
                    appearanceData.BodyVariation = (uint32)charCreateConfigDef["BodyVariation->BodyIndex"][index];
                    found = true;
                    break;
                }
            }
        }
    }
    if (!BoneScale)
        issue(false, true, "First BoneScale found in CharCreateConfigDef.BodyVariation will be exported.");
    else if (!found)
        issue(false, true, "BoneScale won't be exported, as it can't be found in CharCreateConfigDef.BodyVariation.");

    auto setComponentColors = [this, &raceData, &issue](Data::Composite::ComponentType type, auto& fashionArmorElement, auto& armorDisplayColorElement)
    {
        auto const& component = Components[type];
        if (auto const fileData = raceData.GetFileData(component.CompositeToken))
        {
            for (auto const& [channel, color] : component.Colors.Channels | std::views::enumerate)
            {
                if (!fileData->HasColorChannel(channel))
                {
                    fashionArmorElement.Colors[channel].DataID = armorDisplayColorElement[channel].DataID = 1;
                    continue;
                }

                if (!color.ColorDefDataID)
                {
                    issue(true, true, "{} custom color in channel {} won't be exported, as it doesn't have an associated ColorDef.", type, channel + 1);
                    continue;
                }

                fashionArmorElement.Colors[channel].DataID = armorDisplayColorElement[channel].DataID = color.ColorDefDataID;
            }
        }
    };
    auto setComponent = [this, &setComponentColors, &fashion, &issue](Data::Composite::ComponentType type, auto& fashionArmorElement, auto& armorDisplayArmorElement, auto& armorDisplayColorElement)
    {
        auto const& component = Components[type];
        if (!component.CompositeToken)
            return;

        if (!component.SkinDef)
            return issue(true, true, "{} component won't be exported, as it doesn't have an associated SkinDef.", type);

        for (auto const& reference : component.SkinDef->IncomingReferences)
        {
            if (reference.Object->Type->GetTypeInfo().ContentType == Content::OutfitDef)
            {
                if (fashion.Outfit.DataID && fashion.Outfit.DataID != *reference.Object->GetDataID())
                    return issue(true, false, "Pieces from multiple different outfits found, only the first will be exported as the outfit.");

                fashion.Outfit.DataID = *reference.Object->GetDataID();
                Services::Decorations::ArmorDisplay dummy;
                setComponentColors(type, fashion.Outfit, dummy.Colors.ArmorChest);
                return;
            }
        }

        fashionArmorElement.DataID = armorDisplayArmorElement.DataID = *component.SkinDef->GetDataID();
        setComponentColors(type, fashionArmorElement, armorDisplayColorElement);
    };
    using enum Data::Composite::ComponentType;
    auto headComponent = Components[ItemHelm].SkinDef ? ItemHelm : ItemMasque;
    setComponent(ItemCoat,      fashion.ArmorChest,     armorDisplay.Armor.ArmorChest,     armorDisplay.Colors.ArmorChest);
    setComponent(ItemBoots,     fashion.ArmorFeet,      armorDisplay.Armor.ArmorFeet,      armorDisplay.Colors.ArmorFeet);
    setComponent(ItemGloves,    fashion.ArmorHands,     armorDisplay.Armor.ArmorHands,     armorDisplay.Colors.ArmorHands);
    setComponent(headComponent, fashion.ArmorHead,      armorDisplay.Armor.ArmorHead,      armorDisplay.Colors.ArmorHead);
    setComponent(ItemLeggings,  fashion.ArmorLegs,      armorDisplay.Armor.ArmorLegs,      armorDisplay.Colors.ArmorLegs);
    setComponent(ItemShoulders, fashion.ArmorShoulders, armorDisplay.Armor.ArmorShoulders, armorDisplay.Colors.ArmorShoulders);

    fashion.Visible.AquaticHead    = true;
    fashion.Visible.ArmorBack      = true;
    fashion.Visible.ArmorChest     = true;
    fashion.Visible.ArmorFeet      = true;
    fashion.Visible.ArmorHands     = true;
    fashion.Visible.ArmorHead      = true;
    fashion.Visible.ArmorLegs      = true;
    fashion.Visible.ArmorShoulders = true;
    fashion.Visible.Outfit         = true;
    fashion.Visible.WeaponAquaticA = true;
    fashion.Visible.WeaponAquaticB = true;
    fashion.Visible.WeaponTerrestrialAPrimary   = true;
    fashion.Visible.WeaponTerrestrialASecondary = true;
    fashion.Visible.WeaponTerrestrialBPrimary   = true;
    fashion.Visible.WeaponTerrestrialBSecondary = true;

    Export.Fashion.Output = G::Services::DataLink.Make(fashion);
    Export.ArmorDisplay.Output = G::Services::Decorations.Make(armorDisplay);
}

void CompositeViewer::LoadPreset(User::Config::UI::Viewers::CompositeViewer::Preset const& preset, bool appearance, bool armor)
{
    CharCreateLoadout = nullptr;
    Variant = nullptr;

    if (appearance)
    {
        RaceData = &G::Game.Composite.GetRaceSexData(preset.RaceToken);
        RecreateComposite();

        BoneScale = nullptr;
        if (!preset.BoneScale.empty())
        {
            if (preset.BoneScale.starts_with('#'))
                BoneScale = &G::Game.Composite.GetBoneScale(Utils::Scan::Single<uint32>(preset.BoneScale.substr(1), 0));
            else if (auto const itr = std::ranges::find(Composite.GetRaceData().BoneScales, preset.BoneScale, &Data::Composite::BoneScale::Name); itr != Composite.GetRaceData().BoneScales.end())
                BoneScale = &*itr;
        }
        Scale = preset.Scale;
        SkinStyle = preset.SkinStyle;
        SkinPattern = preset.SkinPattern;
    }

    auto setColor = [](Component& component, std::span<User::Config::UI::Viewers::CompositeViewer::Preset::ComponentColor const> preset, Data::Composite::FileData const* fileData = nullptr)
    {
        for (auto&& [channel, componentColor, presetColor] : std::views::zip(std::views::iota(0), component.Colors.Channels, preset))
        {
            if (presetColor.ColorDefDataID)
                componentColor = { presetColor.ColorDefDataID, fileData ? fileData->GetColorChannelMaterialType(channel) : 1 };
            else
                componentColor = Data::Composite::Color { presetColor.Color.Brightness, presetColor.Color.Contrast, presetColor.Color.Hue, presetColor.Color.Saturation, presetColor.Color.Lightness };
        }
    };
    if (appearance)
    {
        setColor(SkinColor, preset.SkinColor);
        setColor(SkinPatternColor, preset.SkinPatternColor);
        setColor(EyeColor, preset.EyeColor);
        setColor(HairColor, preset.HairColor);
    }

    auto setComponent = [this, &setColor](Component& component, User::Config::UI::Viewers::CompositeViewer::Preset::Component const& preset)
    {
        component.CompositeToken = preset.CompositeToken;
        component.ItemDef = G::Game.Content.GetByDataID(Content::ItemDef, preset.ItemDefDataID);
        component.SkinDef = G::Game.Content.GetByDataID(Content::SkinDef, preset.SkinDefDataID);
        setColor(component, preset.Colors, Composite.GetRaceData().GetFileData(component.CompositeToken));
    };
    if (armor)
        for (auto const type : magic_enum::enum_values<Data::Composite::ComponentType>())
            if (type >= Data::Composite::ComponentType::ItemBoots)
                Components[type] = { };
    for (auto const& [type, component] : preset.Components)
        if (component.CompositeToken)
            if (type >= Data::Composite::ComponentType::ItemBoots ? armor : appearance)
                setComponent(Components[type], component);

    UpdateComposite();
}
void CompositeViewer::SavePreset(User::Config::UI::Viewers::CompositeViewer::Preset& preset) const
{
    preset = { };
    preset.RaceToken = Composite.GetRaceToken();

    if (BoneScale)
        preset.BoneScale = BoneScale->Name.empty() ? std::format(L"#{}", BoneScale->GetArrayIndex()) : BoneScale->Name;
    preset.Scale = Scale;
    preset.SkinStyle = SkinStyle;
    preset.SkinPattern = SkinPattern;

    auto setColor = [](Component const& component, std::span<User::Config::UI::Viewers::CompositeViewer::Preset::ComponentColor> preset)
    {
        for (auto&& [componentColor, presetColor] : std::views::zip(component.Colors.Channels, preset))
        {
            if (componentColor.ColorDefDataID)
                presetColor.ColorDefDataID = componentColor.ColorDefDataID;
            else
            {
                presetColor.Color.Brightness = componentColor.Color.Brightness;
                presetColor.Color.Contrast   = componentColor.Color.Contrast;
                presetColor.Color.Hue        = componentColor.Color.Hue;
                presetColor.Color.Saturation = componentColor.Color.Saturation;
                presetColor.Color.Lightness  = componentColor.Color.Lightness;
            }
        }
    };
    setColor(SkinColor, preset.SkinColor);
    setColor(SkinPatternColor, preset.SkinPatternColor);
    setColor(EyeColor, preset.EyeColor);
    setColor(HairColor, preset.HairColor);

    auto setComponent = [&setColor](Component const& component, User::Config::UI::Viewers::CompositeViewer::Preset::Component& preset)
    {
        preset.CompositeToken = component.CompositeToken;
        preset.ItemDefDataID = component.ItemDef ? *component.ItemDef->GetDataID() : 0;
        preset.SkinDefDataID = component.SkinDef ? *component.SkinDef->GetDataID() : 0;
        setColor(component, preset.Colors);
    };
    for (auto const type : magic_enum::enum_values<Data::Composite::ComponentType>())
        if (type >= Data::Composite::ComponentType::HeadBeard || !Composite.GetSkinStyleCount())
            if (auto const& component = Components[type]; component.CompositeToken)
                setComponent(component, preset.Components[type]);
}

void CompositeViewer::OpenComponentPopup(Component& component, ImVec2 pos, std::optional<Data::Composite::ComponentType> filterType)
{
    EditedComponent = &component;
    PendingComponent = component;
    PreviewComponent.reset();
    ComponentPopup.Pos = pos;
    ComponentPopup.FilterType = filterType;

    ComponentPopup.Token.Reload = ComponentPopup.ItemDef.Reload = ComponentPopup.SkinDef.Reload = true;

    I::OpenPopup(ComponentPopup.ID);
}
void CompositeViewer::DrawComponentPopup()
{
    auto const dyes = G::Game.Content.GetByGUID("DC5AE3F8-0D44-4202-9751-2C55D97F9FEF");
    I::SetNextWindowPos(ComponentPopup.Pos, ImGuiCond_Appearing);
    I::SetNextWindowSizeConstraints({ I::GetContentRegionAvail().x, 100 }, { FLT_MAX, FLT_MAX });
    if (scoped::WithColorVar(ImGuiCol_PopupBg, I::GetColorU32(ImGuiCol_WindowBg)))
    if (scoped::Popup("ComponentPopup", ImGuiWindowFlags_NoDecoration))
    {
        Token64 preview;
        std::optional<Data::Composite::Composite::ComponentColors> previewReplaceColors;
        auto selected = false;
        auto canReplaceColors = false;

        if (scoped::TabBar("Sources"))
        {
            if (scoped::TabItem("Token"))
            {
                auto& state = ComponentPopup.Token;
                I::SetNextItemWidth(-FLT_MIN);
                if (I::InputTextWithHint("##Search", ICON_FA_MAGNIFYING_GLASS " Search", &state.FilterString))
                    state.Reload = true;

                if (state.Reload)
                {
                    auto pipeline = std::views::filter([this, &state](auto const& pair)
                    {
                        if (ComponentPopup.FilterType && pair.second.GetType() != ComponentPopup.FilterType)
                            return false;

                        if (!state.FilterString.empty())
                            if (auto const name = pair.first.GetString(); !Utils::String::ContainsCI({ name.data(), name.size() }, state.FilterString))
                                return false;

                        return true;
                    }) | std::views::transform([](auto const& pair) { return &pair.second; });

                    auto raceData = &Composite.GetRaceData();
                    state.FilteredList.assign_range(raceData->FileData | pipeline);
                    while ((raceData = raceData->GetRefRace()))
                    {
                        std::unordered_set overriddenTokens { std::from_range, state.FilteredList | std::views::transform(&Data::Composite::FileData::GetName) };
                        state.FilteredList.append_range(raceData->FileData | pipeline | std::views::filter([overriddenTokens](Data::Composite::FileData const* fileData)
                        {
                            if (overriddenTokens.contains(fileData->GetName()))
                                return false;

                            switch (fileData->GetType())
                            {
                                using enum Data::Composite::ComponentType;
                                case BodyChest:
                                case BodyFeet:
                                case BodyHands:
                                case BodyLegs:
                                case HeadBeard:
                                case HeadFace:
                                case HeadHair:
                                case HeadHorns:
                                    return false;
                                default:
                                    return true;
                            }
                        }));
                    }
                }

                if (scoped::WithStyleVar(ImGuiStyleVar_CellPadding, ImVec2(2, 0)))
                if (scoped::Table("List", 4, ImGuiTableFlags_NoSavedSettings | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable | ImGuiTableFlags_Reorderable | ImGuiTableFlags_Hideable | ImGuiTableFlags_Sortable, { -FLT_MIN, 200 }))
                if (scoped::WithStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2()))
                {
                    I::TableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize, 0, 1);
                    I::TableSetupColumn("Token", ImGuiTableColumnFlags_WidthStretch | ImGuiTableColumnFlags_DefaultSort, 0, 2);
                    I::TableSetupColumn("Component", ImGuiTableColumnFlags_WidthFixed, 90, 3);
                    I::TableSetupColumn("Colors", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize, I::GetTextLineHeight() * 4 + I::GetStyle().ItemInnerSpacing.x * 3, 4);
                    I::TableSetupScrollFreeze(0, 1);
                    I::TableHeadersRow();

                    if (auto const specs = I::TableGetSortSpecs(); specs->SpecsDirty && specs->SpecsCount > 0 || state.Reload)
                    {
                        using Input = Data::Composite::FileData const*;
                        auto sort = [&state, invert = specs->Specs[0].SortDirection == ImGuiSortDirection_Descending](auto&& transform) { Utils::Sort::ComplexSort(state.FilteredList, invert, transform); };
                        switch (specs->SpecsCount ? specs->Specs[0].ColumnUserID : 0)
                        {
                            case 1: sort([](Input fileData) { return fileData->GetPointer(); }); break;
                            case 2: sort([](Input fileData) { return std::string(fileData->GetName().GetString().data()); }); break;
                            case 3: sort([](Input fileData) { return std::make_tuple(fileData->GetType(), fileData->GetName().GetString()); }); break;
                            case 4: sort([](Input fileData) { return std::make_tuple(fileData->GetColorChannelsCount(), fileData->GetName().GetString()); }); break;
                        }
                        specs->SpecsDirty = false;
                    }

                    ImGuiListClipper clipper;
                    clipper.Begin(state.FilteredList.size());
                    if (auto const itr = std::ranges::find(state.FilteredList, PendingComponent.CompositeToken, &Data::Composite::FileData::GetName); itr != state.FilteredList.end())
                        clipper.IncludeItemByIndex(std::distance(state.FilteredList.begin(), itr));
                    while (clipper.Step())
                    {
                        for (auto const fileData : std::span(state.FilteredList.begin() + clipper.DisplayStart, state.FilteredList.begin() + clipper.DisplayEnd))
                        {
                            scoped::WithID(fileData);
                            I::TableNextRow();
                            I::TableNextColumn();
                            if (I::Selectable("##Entry", PendingComponent.CompositeToken == fileData->GetName(), ImGuiSelectableFlags_NoAutoClosePopups | ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap, { 0, I::GetFrameHeight() }))
                            {
                                selected = true;
                                PendingComponent.CompositeToken = fileData->GetName();
                                PendingComponent.ItemDef = nullptr;
                                PendingComponent.SkinDef = nullptr;
                            }
                            if (I::IsWindowAppearing() && PendingComponent.CompositeToken == fileData->GetName())
                                I::ScrollToItem();
                            if (I::IsItemHovered())
                                preview = fileData->GetName();
                            I::SameLine(0, 0);
                            Controls::FileButton((*fileData)["meshBase"], { .Text = "", .HideFileID = true });

                            I::TableNextColumn(); I::TextUnformatted(fileData->GetName().GetString().data());
                            I::TableNextColumn(); I::Text("<c=#4>%s</c>", magic_enum::enum_name(fileData->GetType()).data());
                            I::TableNextColumn(); //I::Text("<c=#8>%u</c>", fileData->GetColorChannelsCount());
                            for (uint32 channel = 0; channel < 4; ++channel)
                            {
                                scoped::WithID(channel);
                                if (fileData->HasColorChannel(channel))
                                {
                                    auto const materialType = fileData->GetColorChannelMaterialType(channel);
                                    auto const materialTypeName = Data::Content::TypeInfo::FindEnumName("MaterialType", materialType).value_or("???");
                                    DrawColorRect("##Color", 0x40FFFFFF, true);
                                    if (scoped::Font(12))
                                        I::RenderTextClipped(I::LastRect().GetTL(), I::LastRect().GetBR(), materialTypeName.data(), materialTypeName.data() + 1, nullptr, { 0.5f, 0.5f });
                                    I::SetItemTooltip("<c=#8>Slot Material:</c> %s", materialTypeName.data());
                                }
                                else
                                    I::Dummy({ I::GetTextLineHeight(), 1 });
                                I::SameLine(0, I::GetStyle().ItemInnerSpacing.x);
                            }
                        }
                    }
                }

                state.Reload = false;
            }

            if (!ComponentPopup.FilterType || ComponentPopup.FilterType >= Data::Composite::ComponentType::ItemBoots && ComponentPopup.FilterType <= Data::Composite::ComponentType::ItemShoulders)
            if (scoped::Disabled(!G::Game.Content.GetType(Content::ItemDef)))
            if (scoped::TabItem("ItemDef"))
            {
                auto& state = ComponentPopup.ItemDef;
                auto const armor = Data::Content::TypeInfo::FindEnumValue("ItemType", "Armor");
                canReplaceColors = true;

                I::SetNextItemWidth(-FLT_MIN);
                if (I::InputTextWithHint("##Search", ICON_FA_MAGNIFYING_GLASS " Search", &state.FilterString))
                    state.Reload = true;

                if (state.Reload)
                {
                    state.FilteredList.assign_range(G::Game.Content.GetType(Content::ItemDef)->Objects | std::views::filter([this, &state, armor, dataID = Utils::Scan::Single<uint32>(state.FilterString, 0)](Data::Content::ContentObject const* itemDef)
                    {
                        if ((uint32)(*itemDef)["Type"] != armor)
                            return false;

                        auto const fileData = Composite.GetRaceData().GetFileData((*itemDef)["itemArmor->Skin->skinArmor->CompositeToken"]);
                        if (!fileData)
                            return false;

                        if (ComponentPopup.FilterType && fileData->GetType() != ComponentPopup.FilterType)
                            return false;

                        if (dataID && *itemDef->GetDataID() != dataID)
                            return false;

                        if (!dataID && !state.FilterString.empty())
                            if (auto const name = itemDef->GetDisplayName(Data::Content::QueryPurpose::Search); !Utils::String::ContainsCI(name, Utils::Encoding::FromUTF8(state.FilterString)))
                                return false;

                        return true;
                    }));
                }

                if (scoped::WithStyleVar(ImGuiStyleVar_CellPadding, ImVec2(2, 0)))
                if (scoped::Table("List", 7, ImGuiTableFlags_NoSavedSettings | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable | ImGuiTableFlags_Reorderable | ImGuiTableFlags_Hideable | ImGuiTableFlags_Sortable, { -FLT_MIN, 200 }))
                if (scoped::WithStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2()))
                {
                    I::TableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize, 0, 1);
                    I::TableSetupColumn("DataID", ImGuiTableColumnFlags_WidthFixed, 60, 2);
                    I::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch | ImGuiTableColumnFlags_DefaultSort, 0, 3);
                    I::TableSetupColumn("Weight", ImGuiTableColumnFlags_WidthFixed, 60, 4);
                    I::TableSetupColumn("Type", ImGuiTableColumnFlags_WidthFixed, 90, 5);
                    I::TableSetupColumn("Component", ImGuiTableColumnFlags_WidthFixed, 100, 6);
                    I::TableSetupColumn("Colors", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize, I::GetTextLineHeight() * 4 + I::GetStyle().ItemInnerSpacing.x * 3, 7);
                    I::TableSetupScrollFreeze(0, 1);
                    I::TableHeadersRow();

                    if (auto const specs = I::TableGetSortSpecs(); specs->SpecsDirty && specs->SpecsCount > 0 || state.Reload)
                    {
                        using Input = Data::Content::ContentObject const*;
                        auto sort = [&state, invert = specs->Specs[0].SortDirection == ImGuiSortDirection_Descending](auto&& transform) { Utils::Sort::ComplexSort(state.FilteredList, invert, transform); };
                        switch (specs->SpecsCount ? specs->Specs[0].ColumnUserID : 0)
                        {
                            case 1: sort([](Input itemDef) { return std::make_tuple(itemDef->GetFullDisplayName(Data::Content::QueryPurpose::Sort), (uint32)(*itemDef)["itemArmor->WeightClass"]); }); break;
                            case 2: sort([](Input itemDef) { return *itemDef->GetDataID(); }); break;
                            case 3: sort([](Input itemDef) { return std::make_tuple(itemDef->GetDisplayName(Data::Content::QueryPurpose::Sort), (uint32)(*itemDef)["itemArmor->WeightClass"]); }); break;
                            case 4: sort([](Input itemDef) { return std::make_tuple((uint32)(*itemDef)["itemArmor->WeightClass"], itemDef->GetDisplayName(Data::Content::QueryPurpose::Sort)); }); break;
                            case 5: sort([](Input itemDef) { return std::make_tuple((uint32)(*itemDef)["itemArmor->Type"], itemDef->GetDisplayName(Data::Content::QueryPurpose::Sort)); }); break;
                            case 6: sort([this](Input itemDef) { return std::make_tuple(Composite.GetRaceData().GetFileData((*itemDef)["itemArmor->Skin->skinArmor->CompositeToken"])->GetType(), itemDef->GetDisplayName(Data::Content::QueryPurpose::Sort)); }); break;
                            case 7: sort([this](Input itemDef) { return std::make_tuple(Composite.GetRaceData().GetFileData((*itemDef)["itemArmor->Skin->skinArmor->CompositeToken"])->GetColorChannelsCount(), itemDef->GetDisplayName(Data::Content::QueryPurpose::Sort)); }); break;
                        }
                        specs->SpecsDirty = false;
                    }

                    auto const fullName = I::TableGetSortSpecs() && I::TableGetSortSpecs()->SpecsCount > 0 && I::TableGetSortSpecs()->Specs[0].ColumnUserID == 1;

                    ImGuiListClipper clipper;
                    clipper.Begin(state.FilteredList.size());
                    if (auto const itr = std::ranges::find(state.FilteredList, PendingComponent.ItemDef); itr != state.FilteredList.end())
                        clipper.IncludeItemByIndex(std::distance(state.FilteredList.begin(), itr));
                    while (clipper.Step())
                    {
                        for (auto const itemDef : std::span(state.FilteredList.begin() + clipper.DisplayStart, state.FilteredList.begin() + clipper.DisplayEnd))
                        {
                            scoped::WithID(itemDef);
                            Data::Content::ContentObject const* skinDef = (*itemDef)["itemArmor->Skin"];
                            Token64 const compositeToken = (*skinDef)["skinArmor->CompositeToken"];
                            auto const fileData = Composite.GetRaceData().GetFileData(compositeToken);
                            Data::Composite::Composite::ComponentColors colors;
                            for (uint32 channel = 0; channel < 4; ++channel)
                                if (fileData->HasColorChannel(channel))
                                    if (Data::Content::ContentObject const* colorDef = (*skinDef)[std::format("skinArmor->ColorChannel{}", 1 + channel)])
                                        colors.Channels[channel] = { *colorDef, fileData->GetColorChannelMaterialType(channel) };

                            I::TableNextRow();
                            I::TableNextColumn();
                            if (I::Selectable("##Entry", PendingComponent.CompositeToken == compositeToken, ImGuiSelectableFlags_NoAutoClosePopups | ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap, { 0, I::GetFrameHeight() }))
                            {
                                selected = true;
                                PendingComponent.CompositeToken = compositeToken;
                                PendingComponent.ItemDef = itemDef;
                                PendingComponent.SkinDef = skinDef;
                                PendingComponent.Colors = colors;
                            }
                            if (I::IsWindowAppearing() && PendingComponent.ItemDef == itemDef)
                                I::ScrollToItem();
                            if (I::IsItemHovered())
                            {
                                preview = compositeToken;
                                previewReplaceColors = colors;
                            }
                            I::SameLine(0, 0);
                            Controls::ContentButton(itemDef, itemDef, { .HideContentIcon = true, .HideContentType = true, .HideContentName = true });

                            I::TableNextColumn();
                            I::Text("<c=#8>%u</c>", *itemDef->GetDataID());

                            I::TableNextColumn();
                            Controls::Texture(itemDef->GetIcon(), { .Size = { 0, I::GetFrameHeight() } });
                            I::SameLine();
                            I::TextUnformatted(Utils::Encoding::ToUTF8(Data::Text::FormatStringEmpty(fullName ? itemDef->GetFullDisplayName(Data::Content::QueryPurpose::Draw) : itemDef->GetDisplayName(Data::Content::QueryPurpose::Draw))).c_str());

                            I::TableNextColumn(); I::Text("<c=#4>%s</c>", Data::Content::TypeInfo::FindEnumName("ItemArmorWeightClass", (uint32)(*itemDef)["itemArmor->WeightClass"]).value_or("???").data());
                            I::TableNextColumn(); I::Text("<c=#4>%s</c>", Data::Content::TypeInfo::FindEnumName("ItemArmorType", (uint32)(*itemDef)["itemArmor->Type"]).value_or("???").data());
                            I::TableNextColumn(); I::Text("<c=#4>%s</c>", magic_enum::enum_name(fileData->GetType()).data());
                            I::TableNextColumn(); //I::Text("<c=#8>%u</c>", fileData->GetColorChannelsCount());
                            for (uint32 channel = 0; channel < 4; ++channel)
                            {
                                scoped::WithID(channel);
                                if (fileData->HasColorChannel(channel) && dyes)
                                {
                                    auto const materialType = fileData->GetColorChannelMaterialType(channel);
                                    auto const materialTypeName = Data::Content::TypeInfo::FindEnumName("MaterialType", materialType).value_or("???");
                                    if (Data::Content::ContentObject const* colorDef = (*skinDef)[std::format("skinArmor->ColorChannel{}", 1 + channel)])
                                    {
                                        DrawColorRect("##Color", *dyes, { *colorDef, materialType });
                                        I::SetItemTooltip("%s\n<c=#8>Slot Material:</c> %s",
                                            Utils::Encoding::ToUTF8(Data::Text::FormatStringEmpty(colorDef->GetDisplayName(Data::Content::QueryPurpose::FieldOnly))).c_str(),
                                            materialTypeName.data());
                                    }
                                    else
                                    {
                                        DrawColorRect("##Color", *dyes, { });
                                        I::SetItemTooltip("<c=#F00>Missing Default ColorDef</c>\n<c=#8>Slot Material:</c> %s", materialTypeName.data());
                                    }
                                }
                                else
                                    I::Dummy({ I::GetTextLineHeight(), 1 });
                                I::SameLine(0, I::GetStyle().ItemInnerSpacing.x);
                            }
                        }
                    }
                }

                state.Reload = false;
            }

            if (!ComponentPopup.FilterType || ComponentPopup.FilterType >= Data::Composite::ComponentType::ItemBoots && ComponentPopup.FilterType <= Data::Composite::ComponentType::ItemShoulders)
            if (scoped::Disabled(!G::Game.Content.GetType(Content::SkinDef)))
            if (scoped::TabItem("SkinDef"))
            {
                auto& state = ComponentPopup.SkinDef;
                auto const armor = Data::Content::TypeInfo::FindEnumValue("ItemType", "Armor");
                canReplaceColors = true;

                I::SetNextItemWidth(-FLT_MIN);
                if (I::InputTextWithHint("##Search", ICON_FA_MAGNIFYING_GLASS " Search", &state.FilterString))
                    state.Reload = true;

                if (state.Reload)
                {
                    state.FilteredList.assign_range(G::Game.Content.GetType(Content::SkinDef)->Objects | std::views::filter([this, &state, armor, dataID = Utils::Scan::Single<uint32>(state.FilterString, 0)](Data::Content::ContentObject const* skinDef)
                    {
                        if ((uint32)(*skinDef)["Type"] != armor)
                            return false;

                        auto const fileData = Composite.GetRaceData().GetFileData((*skinDef)["skinArmor->CompositeToken"]);
                        if (!fileData)
                            return false;

                        if (ComponentPopup.FilterType && fileData->GetType() != ComponentPopup.FilterType)
                            return false;

                        if (dataID && *skinDef->GetDataID() != dataID)
                            return false;

                        if (!dataID && !state.FilterString.empty())
                            if (auto const name = skinDef->GetDisplayName(Data::Content::QueryPurpose::Search); !Utils::String::ContainsCI(name, Utils::Encoding::FromUTF8(state.FilterString)))
                                return false;

                        return true;
                    }));
                }

                if (scoped::WithStyleVar(ImGuiStyleVar_CellPadding, ImVec2(2, 0)))
                if (scoped::Table("List", 7, ImGuiTableFlags_NoSavedSettings | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable | ImGuiTableFlags_Reorderable | ImGuiTableFlags_Hideable | ImGuiTableFlags_Sortable, { -FLT_MIN, 200 }))
                if (scoped::WithStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2()))
                {
                    I::TableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize, 0, 1);
                    I::TableSetupColumn("DataID", ImGuiTableColumnFlags_WidthFixed, 60, 2);
                    I::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch | ImGuiTableColumnFlags_DefaultSort, 0, 3);
                    I::TableSetupColumn("Weight", ImGuiTableColumnFlags_WidthFixed, 60, 4);
                    I::TableSetupColumn("Type", ImGuiTableColumnFlags_WidthFixed, 90, 5);
                    I::TableSetupColumn("Component", ImGuiTableColumnFlags_WidthFixed, 100, 6);
                    I::TableSetupColumn("Colors", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize, I::GetTextLineHeight() * 4 + I::GetStyle().ItemInnerSpacing.x * 3, 7);
                    I::TableSetupScrollFreeze(0, 1);
                    I::TableHeadersRow();

                    if (auto const specs = I::TableGetSortSpecs(); specs->SpecsDirty && specs->SpecsCount > 0 || state.Reload)
                    {
                        using Input = Data::Content::ContentObject const*;
                        auto sort = [&state, invert = specs->Specs[0].SortDirection == ImGuiSortDirection_Descending](auto&& transform) { Utils::Sort::ComplexSort(state.FilteredList, invert, transform); };
                        switch (specs->SpecsCount ? specs->Specs[0].ColumnUserID : 0)
                        {
                            case 1: sort([](Input skinDef) { return std::make_tuple(skinDef->GetFullDisplayName(Data::Content::QueryPurpose::Sort), (uint32)(*skinDef)["skinArmor->WeightClass"]); }); break;
                            case 2: sort([](Input skinDef) { return *skinDef->GetDataID(); }); break;
                            case 3: sort([](Input skinDef) { return std::make_tuple(skinDef->GetDisplayName(Data::Content::QueryPurpose::Sort), (uint32)(*skinDef)["skinArmor->WeightClass"]); }); break;
                            case 4: sort([](Input skinDef) { return std::make_tuple((uint32)(*skinDef)["skinArmor->WeightClass"], skinDef->GetDisplayName(Data::Content::QueryPurpose::Sort)); }); break;
                            case 5: sort([](Input skinDef) { return std::make_tuple((uint32)(*skinDef)["skinArmor->Type"], skinDef->GetDisplayName(Data::Content::QueryPurpose::Sort)); }); break;
                            case 6: sort([this](Input skinDef) { return std::make_tuple(Composite.GetRaceData().GetFileData((*skinDef)["skinArmor->CompositeToken"])->GetType(), skinDef->GetDisplayName(Data::Content::QueryPurpose::Sort)); }); break;
                            case 7: sort([this](Input skinDef) { return std::make_tuple(Composite.GetRaceData().GetFileData((*skinDef)["skinArmor->CompositeToken"])->GetColorChannelsCount(), skinDef->GetDisplayName(Data::Content::QueryPurpose::Sort)); }); break;
                        }
                        specs->SpecsDirty = false;
                    }

                    auto const fullName = I::TableGetSortSpecs() && I::TableGetSortSpecs()->SpecsCount > 0 && I::TableGetSortSpecs()->Specs[0].ColumnUserID == 1;

                    ImGuiListClipper clipper;
                    clipper.Begin(state.FilteredList.size());
                    if (auto const itr = std::ranges::find(state.FilteredList, PendingComponent.SkinDef); itr != state.FilteredList.end())
                        clipper.IncludeItemByIndex(std::distance(state.FilteredList.begin(), itr));
                    while (clipper.Step())
                    {
                        for (auto const skinDef : std::span(state.FilteredList.begin() + clipper.DisplayStart, state.FilteredList.begin() + clipper.DisplayEnd))
                        {
                            scoped::WithID(skinDef);
                            Token64 const compositeToken = (*skinDef)["skinArmor->CompositeToken"];
                            auto const fileData = Composite.GetRaceData().GetFileData(compositeToken);
                            Data::Composite::Composite::ComponentColors colors;
                            for (uint32 channel = 0; channel < 4; ++channel)
                                if (fileData->HasColorChannel(channel))
                                    if (Data::Content::ContentObject const* colorDef = (*skinDef)[std::format("skinArmor->ColorChannel{}", 1 + channel)])
                                        colors.Channels[channel] = { *colorDef, fileData->GetColorChannelMaterialType(channel) };

                            I::TableNextRow();
                            I::TableNextColumn();
                            if (I::Selectable("##Entry", PendingComponent.CompositeToken == compositeToken, ImGuiSelectableFlags_NoAutoClosePopups | ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap, { 0, I::GetFrameHeight() }))
                            {
                                selected = true;
                                PendingComponent.CompositeToken = compositeToken;
                                PendingComponent.ItemDef = nullptr;
                                PendingComponent.SkinDef = skinDef;
                                PendingComponent.Colors = colors;
                            }
                            if (I::IsWindowAppearing() && PendingComponent.SkinDef == skinDef)
                                I::ScrollToItem();
                            if (I::IsItemHovered())
                            {
                                preview = compositeToken;
                                previewReplaceColors = colors;
                            }
                            I::SameLine(0, 0);
                            Controls::ContentButton(skinDef, skinDef, { .HideContentIcon = true, .HideContentType = true, .HideContentName = true });

                            I::TableNextColumn();
                            I::Text("<c=#8>%u</c>", *skinDef->GetDataID());

                            I::TableNextColumn();
                            Controls::Texture(skinDef->GetIcon(), { .Size = { 0, I::GetFrameHeight() } });
                            I::SameLine();
                            I::TextUnformatted(Utils::Encoding::ToUTF8(Data::Text::FormatStringEmpty(fullName ? skinDef->GetFullDisplayName(Data::Content::QueryPurpose::Draw) : skinDef->GetDisplayName(Data::Content::QueryPurpose::Draw))).c_str());

                            I::TableNextColumn(); I::Text("<c=#4>%s</c>", Data::Content::TypeInfo::FindEnumName("ItemArmorWeightClass", (uint32)(*skinDef)["skinArmor->WeightClass"]).value_or("???").data());
                            I::TableNextColumn(); I::Text("<c=#4>%s</c>", Data::Content::TypeInfo::FindEnumName("ItemArmorType", (uint32)(*skinDef)["skinArmor->Type"]).value_or("???").data());
                            I::TableNextColumn(); I::Text("<c=#4>%s</c>", magic_enum::enum_name(fileData->GetType()).data());
                            I::TableNextColumn(); //I::Text("<c=#8>%u</c>", fileData->GetColorChannelsCount());
                            for (uint32 channel = 0; channel < 4; ++channel)
                            {
                                scoped::WithID(channel);
                                if (fileData->HasColorChannel(channel) && dyes)
                                {
                                    auto const materialType = fileData->GetColorChannelMaterialType(channel);
                                    auto const materialTypeName = Data::Content::TypeInfo::FindEnumName("MaterialType", materialType).value_or("???");
                                    if (Data::Content::ContentObject const* colorDef = (*skinDef)[std::format("skinArmor->ColorChannel{}", 1 + channel)])
                                    {
                                        DrawColorRect("##Color", *dyes, { *colorDef, materialType });
                                        I::SetItemTooltip("%s\n<c=#8>Slot Material:</c> %s",
                                            Utils::Encoding::ToUTF8(Data::Text::FormatStringEmpty(colorDef->GetDisplayName(Data::Content::QueryPurpose::FieldOnly))).c_str(),
                                            materialTypeName.data());
                                    }
                                    else
                                    {
                                        DrawColorRect("##Color", *dyes, { });
                                        I::SetItemTooltip("<c=#F00>Missing Default ColorDef</c>\n<c=#8>Slot Material:</c> %s", materialTypeName.data());
                                    }
                                }
                                else
                                    I::Dummy({ I::GetTextLineHeight(), 1 });
                                I::SameLine(0, I::GetStyle().ItemInnerSpacing.x);
                            }
                        }
                    }
                }

                state.Reload = false;
            }
        }

        std::optional<Data::Composite::ComponentType> type, previewType;
        if (PendingComponent.CompositeToken)
            if (auto const fileData = Composite.GetRaceData().GetFileData(PendingComponent.CompositeToken))
                type = fileData->GetType();
        if (preview)
            if (auto const fileData = Composite.GetRaceData().GetFileData(preview))
                previewType = fileData->GetType();

        auto update = false;
        auto const previewComponentTarget = EditedComponent == &PendingComponent && previewType ? &Components[*previewType] : EditedComponent == &PendingComponent && type ? &Components[*type] : EditedComponent;
        if (decltype(PreviewComponent)::value_type previewComponent { previewComponentTarget, preview ? preview : PendingComponent.CompositeToken }; PreviewComponent != previewComponent)
        {
            PreviewComponent = previewComponent;
            update = true;
        }
        if (decltype(PreviewColors)::value_type previewColors { previewComponentTarget, canReplaceColors && ComponentPopup.ReplaceColors ? previewReplaceColors.value_or(PendingComponent.Colors) : previewComponentTarget->Colors }; PreviewColors != previewColors)
        {
            PreviewColors = previewColors;
            update = true;
        }
        if (update)
            UpdateComposite();

        if (scoped::TableDockRight("Footer"))
        {
            I::TableNextColumn();
            if (canReplaceColors)
                I::Checkbox("Replace Colors", &ComponentPopup.ReplaceColors);

            I::TableNextColumn();
            if (scoped::Disabled(!type))
            if (I::Button(!type ? "Add" : std::vformat(EditedComponent == &PendingComponent ? (Composite.HasComponent(*type) ? "Replace {}" : "Add {}") : "Apply {}", std::make_format_args(*type)).c_str()) || type && selected && Config.ApplyOnSelect)
            {
                if (EditedComponent == &PendingComponent) // If adding a new component - switch target to the actual composite component we'll be replacing
                    EditedComponent = &Components[*type];
                EditedComponent->CompositeToken = PendingComponent.CompositeToken;
                EditedComponent->ItemDef = PendingComponent.ItemDef;
                EditedComponent->SkinDef = PendingComponent.SkinDef;
                if (canReplaceColors && ComponentPopup.ReplaceColors)
                    EditedComponent->Colors = PendingComponent.Colors;
                PendingComponent = { };
                PreviewComponent.reset();
                UpdateComposite();
                I::CloseCurrentPopup();
            }
        }
    }
    else if (PreviewComponent)
    {
        PreviewComponent.reset();
        UpdateComposite();
    }
}

struct { uint32 Normal, Hovered, Active; } GetColor(Data::Content::ContentObject const& colorPaletteDef, Data::Composite::Color const& colorShift)
{
    Data::Composite::Pixel base { (uint32)colorPaletteDef["BaseRGB"] };
    std::swap(base.R, base.B);
    base.A = 0xFF;
    base.ColorShift(base, colorShift, 0xFF);
    return { base.Raw, I::ColorLerp(base.Raw, 0xFFFFFFFF, 0.1f), I::ColorLerp(base.Raw, 0xFF000000, 0.1f) };
}
void CompositeViewer::OpenColorPopup(Component& component, uint32 channel, Data::Content::ContentObject const& colorPaletteDef, ImVec2 pos)
{
    if (&component == &PendingComponent)
        return;

    EditedColorChannel = channel;
    EditedComponent = &component;
    PendingComponent = component;
    PreviewColors.reset();
    ColorPopup.Pos = pos;
    auto const oldSelectedColorPalette = ColorPopup.SelectedColorPalette;
    ColorPopup.ColorPalette = ColorPopup.SelectedColorPalette = &colorPaletteDef;

    ColorPopup.ColorPaletteDef.Reload = true;
    ColorPopup.ColorPaletteDef.ResetSorting = ColorPopup.ColorPaletteDef.ResetSortingGrid = ColorPopup.SelectedColorPalette != oldSelectedColorPalette;

    I::OpenPopup(ColorPopup.ID);
}
void CompositeViewer::DrawColorPopup()
{
    I::SetNextWindowPos(ColorPopup.Pos, ImGuiCond_Appearing);
    I::SetNextWindowSizeConstraints({ I::GetContentRegionAvail().x, 100 }, { FLT_MAX, FLT_MAX });
    if (scoped::WithColorVar(ImGuiCol_PopupBg, I::GetColorU32(ImGuiCol_WindowBg)))
    if (scoped::Popup("ColorPopup", ImGuiWindowFlags_NoDecoration))
    {
        auto& pendingColor = PendingComponent.Colors.Channels[EditedColorChannel];
        std::optional<Data::Composite::Composite::ComponentColors> preview;
        auto selected = false;

        if (scoped::TabBar("Sources"))
        {
            if (scoped::TabItem("Values"))
            {
                uint32 const color = GetColor(*ColorPopup.ColorPalette, pendingColor.Color).Normal;
                if (scoped::WithStyleVar(ImGuiStyleVar_CellPadding, I::GetStyle().ItemSpacing / 2))
                if (scoped::WithColorVar(ImGuiCol_FrameBg, 0))
                if (scoped::WithColorVar(ImGuiCol_FrameBgHovered, 0x20FFFFFF))
                if (scoped::WithColorVar(ImGuiCol_FrameBgActive, 0))
                if (scoped::WithColorVar(ImGuiCol_SliderGrab, color))
                if (scoped::WithColorVar(ImGuiCol_SliderGrabActive, color))
                if (scoped::Table("Sliders", 3, ImGuiTableFlags_NoSavedSettings, { -FLT_MIN, 0 }))
                {
                    static constexpr struct
                    {
                        char const* Label;
                        float(Data::Composite::Color::* Field);
                        float Min;
                        float Max;

                        bool Draw(Data::Composite::Color& color, Data::Content::ContentObject const& colorPaletteDef) const
                        {
                            auto& value = color.*Field;
                            scoped::WithID(Label);
                            I::TableNextRow();

                            I::TableNextColumn();
                            I::RightAlignedText(Label);
                            I::Dummy(I::CalcTextSize(Label));

                            I::TableNextColumn();
                            I::SetNextItemWidth(-FLT_MIN);
                            auto const w = I::CalcItemWidth();
                            auto const label_size = I::CalcTextSize(Label, nullptr, true);
                            ImRect bb { I::GetCursorScreenPos(), I::GetCursorScreenPos() + ImVec2(w, label_size.y + I::GetStyle().FramePadding.y * 2.0f) };
                            auto const grab_padding = 2.0f;
                            auto const grab_sz = ImMin(I::GetStyle().GrabMinSize, bb.GetWidth() - grab_padding * 2.0f);
                            auto const center = bb.GetCenter().y;
                            bb.Min = { bb.Min.x + grab_padding + grab_sz * 0.5f, center - 2 };
                            bb.Max = { bb.Max.x - grab_padding - grab_sz * 0.5f, center + 3 };
                            uint32 const colorSlices = std::ceil(bb.GetWidth() / 4);
                            auto const sliceWidth = bb.GetWidth() / colorSlices;
                            for (uint32 i = 0; i < colorSlices; ++i)
                            {
                                auto left = color, right = color;
                                left.*Field = Min + (Max - Min) / colorSlices * i;
                                right.*Field = Min + (Max - Min) / colorSlices * (i + 1);
                                left.UpdateColorShiftMatrix();
                                right.UpdateColorShiftMatrix();
                                uint32 const l = GetColor(colorPaletteDef, left).Normal, r = GetColor(colorPaletteDef, right).Normal;
                                I::GetWindowDrawList()->AddRectFilledMultiColor({ bb.Min.x + sliceWidth * i, bb.Min.y }, { bb.Min.x + sliceWidth * (i + 1), bb.Max.y }, l, r, r, l);
                            }

                            auto edited = false;
                            edited |= I::SliderFloat("##Slider", &value, Min, Max, "");

                            I::TableNextColumn();
                            I::SetNextItemWidth(50);
                            if (Field == &Data::Composite::Color::Hue)
                            {
                                auto hue = Radians(value).GetDegrees();
                                edited |= I::DragFloat("##Input", &hue, 360.0f / 300.0f, 0.0f, 360.0f, "%.1f");
                                value = Degrees(hue).GetRadians();
                            }
                            else
                                edited |= I::DragFloat("##Input", &value, (Max - Min) / 300.0f, Min, Max);
                            if (I::IsItemHovered())
                                I::SetMouseCursor(ImGuiMouseCursor_ResizeEW);

                            return edited;
                        }
                    } sliders[]
                    {
                        { "Brightness", &Data::Composite::Color::Brightness, -1.0f, 1.0f },
                        { "Contrast",   &Data::Composite::Color::Contrast,    0.0f, 2.0f },
                        { "Hue",        &Data::Composite::Color::Hue,         0.0f, 2.0f * std::numbers::pi_v<float> },
                        { "Saturation", &Data::Composite::Color::Saturation,  0.0f, 2.0f },
                        { "Lightness",  &Data::Composite::Color::Lightness,   0.0f, 2.0f },
                    };

                    I::TableSetupColumn("Label", ImGuiTableColumnFlags_WidthFixed, std::ranges::max(sliders | std::views::transform([](auto const& slider) { return I::CalcTextSize(slider.Label).x; })));
                    I::TableSetupColumn("Slider", ImGuiTableColumnFlags_WidthStretch);
                    I::TableSetupColumn("Input", ImGuiTableColumnFlags_WidthFixed, 50);

                    auto edited = false;
                    for (auto const& slider : sliders)
                        edited |= slider.Draw(pendingColor.Color, *ColorPopup.ColorPalette);

                    if (edited)
                    {
                        pendingColor.ColorDefDataID = 0;
                        pendingColor.Color.UpdateColorShiftMatrix();
                    }
                }

                auto const materialType = PendingComponent.CompositeToken ? Composite.GetRaceData().GetFileData(PendingComponent.CompositeToken)->GetColorChannelMaterialType(EditedColorChannel) : 1;

                Vector3 const refColor = Data::Composite::Pixel(GetColor(*ColorPopup.SelectedColorPalette, pendingColor.Color).Normal);
                std::vector<Data::Content::ContentObject const*> colorDefs { std::from_range, (*ColorPopup.SelectedColorPalette)["Color->Name"] };
                Utils::Sort::ComplexSort(colorDefs, false, [this, materialType, refColor](Data::Content::ContentObject const* colorDef)
                {
                    return (Data::Composite::Pixel(GetColor(*ColorPopup.SelectedColorPalette, { *colorDef, materialType }).Normal) - refColor).LengthSquared();
                });

                I::AlignTextToFramePadding();
                I::TextUnformatted("Closest ColorDefs:");
                I::SameLine();
                for (auto const [index, colorDef] : colorDefs | std::views::enumerate)
                {
                    if (index)
                        I::SameLine(0, 0);

                    if (I::GetContentRegionAvail().x < I::GetFrameHeight())
                    {
                        I::NewLine();
                        break;
                    }

                    scoped::WithID(colorDef);
                    Data::Composite::Composite::ComponentColor const closestColor { *colorDef->GetDataID(), materialType };
                    if (DrawColorButton("##ClosestColorDef", *ColorPopup.ColorPalette, closestColor.Color))
                    {
                        selected = true;
                        pendingColor = closestColor;
                    }
                    if (I::IsItemHovered())
                    {
                        preview = PendingComponent.Colors;
                        preview->Channels[EditedColorChannel] = closestColor;
                    }
                    I::SetItemTooltip("%s", Utils::Encoding::ToUTF8(Data::Text::FormatStringEmpty(colorDef->GetDisplayName(Data::Content::QueryPurpose::FieldOnly))).c_str());
                }
            }

            if (scoped::TabItem("ColorPaletteDef"))
            {
                auto& state = ColorPopup.ColorPaletteDef;

                Controls::ContentButton(ColorPopup.SelectedColorPalette, &ColorPopup.SelectedColorPalette, { .HideContentIcon = true, .HideContentType = true, .HideContentName = true });
                I::SameLine(0, 0);
                I::SetNextItemWidth(-FLT_MIN);
                if (Controls::FilteredComboBox("##ColorPalette", ColorPopup.SelectedColorPalette, Utils::Sort::ComplexSorted(G::Game.Content.GetType(Content::ColorPaletteDef)->Objects, false, [](Data::Content::ContentObject const* colorPaletteDef) { return colorPaletteDef->GetDisplayName(Data::Content::QueryPurpose::Sort); }),
                {
                    .Formatter = [](Data::Content::ContentObject const* const& value) { return Utils::Encoding::ToUTF8(value->GetDisplayName(Data::Content::QueryPurpose::Search)); },
                }))
                    state.Reload = true;

                if (scoped::TableDockRight("Search", I::CalcTextSize(ICON_FA_LIST " " ICON_FA_GRID).x + I::GetStyle().FramePadding.x * 2))
                {
                    I::TableNextColumn();
                    I::SetNextItemWidth(-FLT_MIN);
                    if (I::InputTextWithHint("##Search", ICON_FA_MAGNIFYING_GLASS " Search", &state.FilterString))
                        state.Reload = true;

                    I::TableNextColumn();
                    if (I::Button(std::format("<c=#{}>{}</c> <c=#{}>{}</c>", state.Grid ? "4" : "F", ICON_FA_LIST, state.Grid ? "F" : "4", ICON_FA_GRID).c_str()))
                    {
                        state.Grid ^= true;
                        state.Reload = true;
                    }
                }

                auto const& colorPaletteDef = *ColorPopup.SelectedColorPalette;
                auto const isDyesColorPalette = *colorPaletteDef.GetGUID() == "DC5AE3F8-0D44-4202-9751-2C55D97F9FEF";
                if (state.Reload)
                {
                    state.ColorPaletteEntries.clear();
                    for (auto const& [index, colorDef] : colorPaletteDef["Color->Name"] | std::views::enumerate)
                    {
                        state.ColorPaletteEntries.try_emplace(colorDef,
                            index,
                            colorPaletteDef["Color->SortHue"][index],
                            colorPaletteDef["Color->SortMaterial"][index],
                            colorPaletteDef["Color->SortSet"][index],
                            colorPaletteDef["Color->MTX"][index]);
                    }
                    state.FilteredList.assign_range(colorPaletteDef["Color->Name"] | std::views::filter([this, &state, dataID = Utils::Scan::Single<uint32>(state.FilterString, 0)](Data::Content::ContentObject const* colorDef)
                    {
                        if (dataID && *colorDef->GetDataID() != dataID)
                            return false;

                        if (!dataID && !state.FilterString.empty())
                            if (auto const name = colorDef->GetDisplayName(Data::Content::QueryPurpose::FieldOnly); !Utils::String::ContainsCI(name, Utils::Encoding::FromUTF8(state.FilterString)))
                                return false;

                        return true;
                    }));
                }

                static std::array<std::vector<uint32>, 3> dyeSortEntryGroupTextID
                { {
                    { 46559, 46859, 46868, 48870, 47457, 47138, 46203, 47429 },
                    { 49421, 47981, 47636 },
                    { 47167, 48176, 48380, 48004, 46465, 47768, 47945, 46313, 46486, 48423, 48195, 48030, 49173, 47487, 47722, 49072 },
                } };
                auto getGroup = Utils::Visitor::Overloaded
                {
                    [](ColorPaletteEntry const& colorPaletteEntry, uint32 sort)
                    {
                        uint32 group = 0;
                        switch (sort)
                        {
                            case 0: group = colorPaletteEntry.SortHue / 1000; break;
                            case 1: group = colorPaletteEntry.SortMaterial / 1000; break;
                            case 2: group = colorPaletteEntry.SortSet / 1000; break;
                            default: return 0u;
                        }
                        return group < dyeSortEntryGroupTextID[sort].size() ? dyeSortEntryGroupTextID[sort][group] : 0u;
                    },
                    [&state](this auto&& self, Data::Content::ContentObject const* colorDef, uint32 sort)
                    {
                        return self(state.ColorPaletteEntries.at(colorDef), sort);
                    },
                };

                if (state.Grid)
                {
                    uint32 sort = 3;
                    if (scoped::WithStyleVar(ImGuiStyleVar_CellPadding, ImVec2(2, 0)))
                    if (scoped::WithStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2()))
                    if (scoped::Table("Headers", 6, ImGuiTableFlags_NoSavedSettings | ImGuiTableFlags_Sortable, { -FLT_MIN, 0 }))
                    {
                        I::TableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_DefaultSort, 0, 1);
                        I::TableSetupColumn("DataID", ImGuiTableColumnFlags_WidthFixed, 0, 2);
                        I::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthFixed, 0, 3);
                        I::TableSetupColumn("Hue", ImGuiTableColumnFlags_WidthFixed, 0, 4);
                        I::TableSetupColumn("Material", ImGuiTableColumnFlags_WidthFixed, 0, 5);
                        I::TableSetupColumn("Set", ImGuiTableColumnFlags_WidthFixed, 0, 6);
                        I::TableHeadersRow();

                        if (state.ResetSortingGrid)
                        {
                            state.ResetSortingGrid = false;
                            I::TableSetColumnSortDirection(0/*isDyesColorPalette ? 3 : 0*/, ImGuiSortDirection_Ascending, false);
                        }

                        if (auto const specs = I::TableGetSortSpecs(); specs->SpecsDirty && specs->SpecsCount > 0 || state.Reload)
                        {
                            using Input = Data::Content::ContentObject const*;
                            auto sort = [&state, invert = specs->Specs[0].SortDirection == ImGuiSortDirection_Descending](auto&& transform) { Utils::Sort::ComplexSort(state.FilteredList, invert, transform); };
                            switch (specs->SpecsCount ? specs->Specs[0].ColumnUserID : 0)
                            {
                                case 1: sort([&state](Input colorDef) { return state.ColorPaletteEntries.at(colorDef).Index; }); break;
                                case 2: sort([](Input colorDef) { return *colorDef->GetDataID(); }); break;
                                case 3: sort([](Input colorDef) { return colorDef->GetDisplayName(Data::Content::QueryPurpose::FieldOnly); }); break;
                                case 4: sort([&state](Input colorDef) { return state.ColorPaletteEntries.at(colorDef).SortHue; }); break;
                                case 5: sort([&state](Input colorDef) { return state.ColorPaletteEntries.at(colorDef).SortMaterial; }); break;
                                case 6: sort([&state](Input colorDef) { return state.ColorPaletteEntries.at(colorDef).SortSet; }); break;
                            }
                            specs->SpecsDirty = false;
                        }

                        if (auto const specs = I::TableGetSortSpecs(); specs->SpecsCount > 0)
                            sort = specs->Specs[0].ColumnUserID - 4;
                    }

                    if (scoped::Child("##Grid", { -FLT_MIN, 200 - I::GetTextLineHeight() }, ImGuiChildFlags_FrameStyle))
                    if (scoped::WithStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2()))
                    {
                        uint32 lastGroup = 0;
                        for (auto const colorDef : state.FilteredList)
                        {
                            scoped::WithID(colorDef);
                            Data::Composite::Composite::ComponentColor const color { *colorDef->GetDataID(), PendingComponent.CompositeToken ? Composite.GetRaceData().GetFileData(PendingComponent.CompositeToken)->GetColorChannelMaterialType(EditedColorChannel) : 1 };
                            auto const group = getGroup(colorDef, sort);
                            auto const newGroup = group && group != lastGroup;
                            I::SameLine(0, 0);
                            if (I::GetContentRegionAvail().x < I::GetFrameHeight() || lastGroup && newGroup)
                                I::NewLine();
                            if (newGroup)
                                I::Text("<c=#8>%s</c>", Utils::Encoding::ToUTF8(Data::Text::FormatString(group)).c_str());
                            if (DrawColorButton("##Entry", *ColorPopup.ColorPalette, color.Color, state.ColorPaletteEntries.at(colorDef).MTX))
                            {
                                selected = true;
                                pendingColor = color;
                            }
                            if (I::IsItemHovered())
                            {
                                preview = PendingComponent.Colors;
                                preview->Channels[EditedColorChannel] = color;
                            }
                            I::SetItemTooltip("%s", Utils::Encoding::ToUTF8(Data::Text::FormatStringEmpty(colorDef->GetDisplayName(Data::Content::QueryPurpose::FieldOnly))).c_str());
                            lastGroup = group;
                        }
                    }
                }
                else
                {
                    if (scoped::WithStyleVar(ImGuiStyleVar_CellPadding, ImVec2(2, 0)))
                    if (scoped::Table("List", 7, ImGuiTableFlags_NoSavedSettings | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable | ImGuiTableFlags_Reorderable | ImGuiTableFlags_Hideable | ImGuiTableFlags_Sortable, { -FLT_MIN, 200 }))
                    if (scoped::WithStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2()))
                    {
                        I::TableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize, 0, 1);
                        I::TableSetupColumn("DataID", ImGuiTableColumnFlags_WidthFixed, 60, 2);
                        I::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch | ImGuiTableColumnFlags_DefaultSort, 0, 3);
                        I::TableSetupColumn("Colors", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize | ImGuiTableColumnFlags_NoSort, I::GetTextLineHeight() * 4 + I::GetStyle().ItemInnerSpacing.x * 3);
                        I::TableSetupColumn("Hue", ImGuiTableColumnFlags_WidthFixed, 80, 4);
                        I::TableSetupColumn("Material", ImGuiTableColumnFlags_WidthFixed, 135, 5);
                        I::TableSetupColumn("Set", ImGuiTableColumnFlags_WidthFixed, 145, 6);
                        I::TableSetupScrollFreeze(0, 1);
                        I::TableHeadersRow();

                        if (state.ResetSorting)
                        {
                            state.ResetSorting = false;
                            I::TableSetColumnSortDirection(2/*isDyesColorPalette ? 4 : 0*/, ImGuiSortDirection_Ascending, false);
                        }

                        if (auto const specs = I::TableGetSortSpecs(); specs->SpecsDirty && specs->SpecsCount > 0 || state.Reload)
                        {
                            using Input = Data::Content::ContentObject const*;
                            auto sort = [&state, invert = specs->Specs[0].SortDirection == ImGuiSortDirection_Descending](auto&& transform) { Utils::Sort::ComplexSort(state.FilteredList, invert, transform); };
                            switch (specs->SpecsCount ? specs->Specs[0].ColumnUserID : 0)
                            {
                                case 1: sort([&state](Input colorDef) { return state.ColorPaletteEntries.at(colorDef).Index; }); break;
                                case 2: sort([](Input colorDef) { return *colorDef->GetDataID(); }); break;
                                case 3: sort([](Input colorDef) { return colorDef->GetDisplayName(Data::Content::QueryPurpose::FieldOnly); }); break;
                                case 4: sort([&state](Input colorDef) { return state.ColorPaletteEntries.at(colorDef).SortHue; }); break;
                                case 5: sort([&state](Input colorDef) { return state.ColorPaletteEntries.at(colorDef).SortMaterial; }); break;
                                case 6: sort([&state](Input colorDef) { return state.ColorPaletteEntries.at(colorDef).SortSet; }); break;
                            }
                            specs->SpecsDirty = false;
                        }

                        ImGuiListClipper clipper;
                        clipper.Begin(state.FilteredList.size());
                        if (auto const itr = std::ranges::find(state.FilteredList, G::Game.Content.GetByDataID(Content::ColorDef, pendingColor.ColorDefDataID)); itr != state.FilteredList.end())
                            clipper.IncludeItemByIndex(std::distance(state.FilteredList.begin(), itr));
                        while (clipper.Step())
                        {
                            for (auto const colorDef : std::span(state.FilteredList.begin() + clipper.DisplayStart, state.FilteredList.begin() + clipper.DisplayEnd))
                            {
                                scoped::WithID(colorDef);
                                Data::Composite::Composite::ComponentColor const color { *colorDef->GetDataID(), PendingComponent.CompositeToken ? Composite.GetRaceData().GetFileData(PendingComponent.CompositeToken)->GetColorChannelMaterialType(EditedColorChannel) : 1 };
                                auto const& colorPaletteEntry = state.ColorPaletteEntries.at(colorDef);

                                I::TableNextRow();
                                I::TableNextColumn();
                                if (I::Selectable("##Entry", pendingColor.ColorDefDataID == *colorDef->GetDataID(), ImGuiSelectableFlags_NoAutoClosePopups | ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap, { 0, I::GetFrameHeight() }))
                                {
                                    selected = true;
                                    pendingColor = color;
                                }
                                if (I::IsWindowAppearing() && pendingColor.ColorDefDataID == *colorDef->GetDataID())
                                    I::ScrollToItem();
                                if (I::IsItemHovered())
                                {
                                    preview = PendingComponent.Colors;
                                    preview->Channels[EditedColorChannel] = color;
                                }
                                I::SameLine(0, 0);
                                Controls::ContentButton(colorDef, colorDef, { .HideContentIcon = true, .HideContentType = true, .HideContentName = true });

                                I::TableNextColumn();
                                I::Text("<c=#8>%u</c>", *colorDef->GetDataID());

                                I::TableNextColumn();
                                DrawColorRect("##Color", colorPaletteDef, color.Color);
                                I::SameLine(0, I::GetStyle().ItemInnerSpacing.x);
                                I::Text("%s%s", Utils::Encoding::ToUTF8(Data::Text::FormatStringEmpty(colorDef->GetDisplayName(Data::Content::QueryPurpose::FieldOnly))).c_str(), colorPaletteEntry.MTX ? " <c=#4>" ICON_FA_STAR "</c>" : "");

                                I::TableNextColumn();
                                for (uint32 materialType = 1; materialType <= 4; ++materialType)
                                {
                                    scoped::WithID(materialType);
                                    DrawColorRect("##Material", colorPaletteDef, { *colorDef, materialType });
                                    I::SetItemTooltip("<c=#8>Material:</c> %s", Data::Content::TypeInfo::FindEnumName("MaterialType", materialType).value_or("").data());
                                    I::SameLine(0, I::GetStyle().ItemInnerSpacing.x);
                                }

                                I::TableNextColumn(); I::Text("<c=#8>%s</c> %u", Utils::Encoding::ToUTF8(Data::Text::FormatString(getGroup(colorPaletteEntry, 0))).c_str(), colorPaletteEntry.SortHue);
                                I::TableNextColumn(); I::Text("<c=#8>%s</c> %u", Utils::Encoding::ToUTF8(Data::Text::FormatString(getGroup(colorPaletteEntry, 1))).c_str(), colorPaletteEntry.SortMaterial);
                                I::TableNextColumn(); I::Text("<c=#8>%s</c> %u", Utils::Encoding::ToUTF8(Data::Text::FormatString(getGroup(colorPaletteEntry, 2))).c_str(), colorPaletteEntry.SortSet);
                            }
                        }
                    }
                }

                state.Reload = false;
            }
        }

        if (decltype(PreviewColors)::value_type previewColors { EditedComponent, preview.value_or(PendingComponent.Colors) }; PreviewColors != previewColors)
        {
            PreviewColors = previewColors;
            UpdateComposite();
        }

        if (scoped::TableDockRight("Footer"))
        {
            auto const oldColor = GetColor(*ColorPopup.ColorPalette, EditedComponent->Colors.Channels[EditedColorChannel].Color);
            auto const newColor = GetColor(*ColorPopup.ColorPalette, pendingColor.Color);

            I::TableNextColumn();
            auto const pos = I::GetCursorScreenPos();
            I::GetWindowDrawList()->AddRectFilled(pos, { pos.x + (int32)(I::GetContentRegionAvail().x / 2), pos.y + I::GetFrameHeight() }, oldColor.Normal, I::GetStyle().FrameRounding, ImDrawFlags_RoundCornersLeft);
            I::GetWindowDrawList()->AddRectFilled({ pos.x + (int32)(I::GetContentRegionAvail().x / 2), pos.y }, { pos.x + I::GetContentRegionAvail().x, pos.y + I::GetFrameHeight() }, newColor.Normal, I::GetStyle().FrameRounding, ImDrawFlags_RoundCornersRight);

            I::TableNextColumn();
            if (I::Button("Apply") || selected && Config.ApplyOnSelect)
            {
                EditedComponent->Colors.Channels[EditedColorChannel] = pendingColor;
                PendingComponent = { };
                PreviewColors.reset();
                UpdateComposite();
                I::CloseCurrentPopup();
            }
        }
    }
    else if (PreviewColors && !I::IsPopupOpen("ComponentPopup"))
    {
        PreviewColors.reset();
        UpdateComposite();
    }
}
bool CompositeViewer::DrawColorButton(char const* id, Data::Content::ContentObject const& colorPaletteDef, Data::Composite::Color const& colorShift, bool mtx, bool notExported)
{
    auto color = GetColor(colorPaletteDef, colorShift);
    if (notExported)
    {
        color.Normal = I::GetColorU32(color.Normal, 0.25f);
        color.Hovered = I::GetColorU32(color.Hovered, 0.25f);
        color.Active = I::GetColorU32(color.Active, 0.25f);
    }
    if (scoped::WithColorVar(ImGuiCol_Button, color.Normal))
    if (scoped::WithColorVar(ImGuiCol_ButtonHovered, color.Hovered))
    if (scoped::WithColorVar(ImGuiCol_ButtonActive, color.Active))
    {
        auto const result = I::Button(id, I::GetFrameSquare());
        if (mtx)
            I::RenderTextClipped(I::LastRect().GetTL(), I::LastRect().GetBR(), "<c=#4>" ICON_FA_STAR "</c>", nullptr, nullptr, { 0.5f, 0.5f });
        return result;
    }

    return false;
}
void CompositeViewer::DrawColorRect(char const* id, Data::Content::ContentObject const& colorPaletteDef, Data::Composite::Color const& colorShift)
{
    DrawColorRect(id, GetColor(colorPaletteDef, colorShift).Normal);
}
void CompositeViewer::DrawColorRect(char const* id, uint32 color, bool outline)
{
    auto const pos = I::GetCursorScreenPos() + ImVec2(0, (I::GetFrameHeight() - I::GetTextLineHeight()) / 2);
    auto const size = ImVec2(I::GetTextLineHeight(), I::GetTextLineHeight());
    if (outline)
        I::GetWindowDrawList()->AddRect(pos, pos + size, color, I::GetStyle().FrameRounding);
    else
        I::GetWindowDrawList()->AddRectFilled(pos, pos + size, color, I::GetStyle().FrameRounding);

    I::ItemSize(size);
    I::ItemAdd({ pos, pos + size }, I::GetID(id));
}

}
