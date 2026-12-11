export module GW2Viewer.UI.Windows.ContentIndex;
import GW2Viewer.Common;
import GW2Viewer.UI.Controls;
import GW2Viewer.UI.ImGui;
import GW2Viewer.UI.Windows.Window;
import GW2Viewer.User.ContentIndex;
import GW2Viewer.Utils.Visitor;
import std;
#include "Macros.h"

export namespace GW2Viewer::UI::Windows
{

struct ContentIndex : Window
{
    uint32 SelectedBuild = 0;

    std::string Title() override { return "Content Index"; }
    void Draw() override
    {
        if (scoped::Child("Builds", { 100, 0 }, ImGuiChildFlags_ResizeX, ImGuiWindowFlags_NoSavedSettings))
        {
            if (I::Button(ICON_FA_ARROW_ROTATE_RIGHT " Refresh"))
                G::ContentIndex.Enumerate();

            if (scoped::ListBox("##Builds", { -FLT_MIN, -FLT_MIN }))
                for (auto const& [build, _] : G::ContentIndex.IndexByBuild)
                    if (I::Selectable(std::to_string(build).c_str(), SelectedBuild == build))
                        SelectedBuild = build;
        }

        I::SameLine();
        if (scoped::Child("Tree", { }, ImGuiChildFlags_Borders | ImGuiChildFlags_FrameStyle))
        {
            if (scoped::WithStyleVar(ImGuiStyleVar_ItemSpacing, { 0, 0 }))
            if (scoped::WithStyleVarX(ImGuiStyleVar_ItemInnerSpacing, 0))
            if (scoped::WithStyleVar(ImGuiStyleVar_CellPadding, { I::GetStyle().FramePadding.x, 0 }))
            if (scoped::WithStyleVar(ImGuiStyleVar_IndentSpacing, 16))
            if (scoped::Table("Tree", 2, ImGuiTableFlags_NoSavedSettings | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable))
            {
                I::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthFixed, 300);
                I::TableSetupColumn("Current", ImGuiTableColumnFlags_WidthStretch);
                I::TableSetupScrollFreeze(0, 1);
                I::TableHeadersRow();

                if (SelectedBuild)
                {
                    auto pIndex = G::ContentIndex.Get(SelectedBuild);
                    if (!pIndex)
                        pIndex = G::ContentIndex.Load(SelectedBuild);

                    if (pIndex)
                    {
                        auto const& index = *pIndex;

                        Utils::Visitor::Overloaded
                        {
                            [&index](this auto&& recurse, User::ContentIndex::ContentNamespace const& ns) -> void
                            {
                                I::TableNextRow();
                                I::TableNextColumn();
                                auto const open = I::TreeNodeEx(&ns, ImGuiTreeNodeFlags_AllowOverlap | ImGuiTreeNodeFlags_FramePadding | ImGuiTreeNodeFlags_SpanAllColumns, ICON_FA_FOLDER " %s", ns.GetDisplayName().data());

                                if (open)
                                {
                                    for (auto const child : ns.GetChildNamespaces(index))
                                        recurse(*child);
                                    for (auto const& child : ns.GetChildObjects(index))
                                        recurse(*child);
                                    I::TreePop();
                                }
                            },
                            [&index](this auto&& recurse, User::ContentIndex::ContentObject const& object) -> void
                            {
                                I::TableNextRow();
                                I::TableNextColumn();
                                auto const open = I::TreeNodeEx(&object, ImGuiTreeNodeFlags_AllowOverlap | ImGuiTreeNodeFlags_FramePadding | ImGuiTreeNodeFlags_SpanAllColumns, "%s", std::format("{} {}", object.GUID, object.GetType(index).GetDisplayName(index)).c_str());

                                I::TableNextColumn();
                                Controls::ContentButton(object.GetContentObject(), object.GetContentObject());

                                if (open)
                                {
                                    for (auto const child : object.GetChildObjects(index))
                                        recurse(*child);
                                    I::TreePop();
                                }
                            },
                        }(index.GetNamespaceRoot());
                    }
                }
            }
        }
    }
};

}

export namespace GW2Viewer::G::Windows { UI::Windows::ContentIndex ContentIndex; }
