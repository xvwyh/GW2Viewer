export module GW2Viewer.UI.Controls:FilteredComboBox;
import GW2Viewer.UI.ImGui;
import std;
#include "Macros.h"

export namespace GW2Viewer::UI::Controls
{

template<typename T>
struct FilteredComboBoxOptions
{
    std::string* Input = nullptr;
    float MaxHeight = (I::GetFontSize() + I::GetStyle().ItemSpacing.y) * 8 - I::GetStyle().ItemSpacing.y + I::GetStyle().FramePadding.x * 2;
    std::function<std::string(T const& value)> Formatter = [](T const& value) { return std::format("{}", value); };
    std::function<bool(T const& value, ImGuiTextFilter const& filter, FilteredComboBoxOptions const& options)> Filter = [](T const& value, ImGuiTextFilter const& filter, FilteredComboBoxOptions const& options)
    {
        return filter.PassFilter(options.Formatter(value).c_str());
    };
    std::function<bool(T const& value, bool selected, FilteredComboBoxOptions const& options)> Draw = [](T const& value, bool selected, FilteredComboBoxOptions const& options)
    {
        auto const result = I::Selectable(options.Formatter(value).c_str(), selected);
        if (selected && I::IsWindowAppearing())
            I::ScrollToItem();
        return result;
    };
};

template<typename T, typename Range>
bool FilteredComboBox(char const* label, T& currentValue, Range&& values, FilteredComboBoxOptions<T> options = { })
{
    bool result = false;

    static constexpr std::string_view name = "##FilteredComboBoxContents";
    auto const id = I::GetIDWithSeed(name.data(), name.data() + name.size(), I::GetID(label));

    auto popup = [&]
    {
        scoped::OverrideID(id);

        static ImGuiTextFilter filter;
        if (I::IsWindowAppearing())
        {
            I::SetKeyboardFocusHere();
            filter.Clear();
        }
        I::SetNextItemShortcut(ImGuiMod_Ctrl | ImGuiKey_F);
        filter.Draw("##Filter", -FLT_MIN);

        I::SetNextWindowSizeConstraints({ 0, 0 }, { FLT_MAX, options.MaxHeight });
        if (scoped::Child("##Items", { -FLT_MIN, 0 }, ImGuiChildFlags_NavFlattened | ImGuiChildFlags_AutoResizeY))
        {
            for (auto const& value : values)
            {
                if (options.Filter(value, filter, options))
                {
                    if (options.Draw(value, currentValue == value, options))
                    {
                        result = true;
                        currentValue = value;
                        I::CloseCurrentPopup();
                    }
                }
            }
        }
    };

    if (scoped::WithStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(I::GetStyle().FramePadding.x, I::GetStyle().FramePadding.x)))
    if (options.Input)
    {
        auto const width = I::CalcItemWidth();
        auto const cursor = I::GetCursorScreenPos();
        I::SetNextItemWidth(std::max(FLT_MIN, width - I::GetFrameHeight()));
        if (I::InputText("##FilteredComboBoxInput", options.Input) && (void*)options.Input != (void*)&currentValue)
        {
            result = true;
            auto found = false;
            for (auto const& value : values)
            {
                if (options.Formatter(value) == *options.Input)
                {
                    currentValue = value;
                    found = true;
                    break;
                }
            }
            if (!found)
                currentValue = { };
        }
        I::SameLine(0, 0);
        auto const pressed = I::Button("##FilteredComboBoxButton", I::GetFrameSquare());
        I::RenderArrow(I::GetWindowDrawList(), I::LastRect().GetTL() + ImVec2(0, I::GetStyle().FramePadding.y), I::GetColorU32(ImGuiCol_Text), ImGuiDir_Down, 1.0f);
        auto const popup_id = ImHashStr("##ComboPopup", 0, I::GetID(label));
        auto popup_open = I::IsPopupOpen(popup_id, ImGuiPopupFlags_None);
        if (pressed && !popup_open)
        {
            I::OpenPopupEx(popup_id, ImGuiPopupFlags_None);
            popup_open = true;
        }

        if (popup_open && I::BeginComboPopup(popup_id, { cursor, I::LastRect().GetBR() }, ImGuiComboFlags_HeightLargest))
        {
            popup();
            I::EndCombo();
        }
    }
    else
    {
        if (scoped::Combo(label, options.Formatter(currentValue).c_str(), ImGuiComboFlags_HeightLargest))
            popup();
    }

    return result;
}

}
