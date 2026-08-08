export module GW2Viewer.UI.Controls:VoiceButton;
import GW2Viewer.Common;
import GW2Viewer.Data.Content;
import GW2Viewer.Data.Encryption;
import GW2Viewer.Data.Encryption.Asset;
import GW2Viewer.Data.Game;
import GW2Viewer.UI.ImGui;
import GW2Viewer.User.Config;
import GW2Viewer.Utils.Format;
import std;
#include "Macros.h"

export namespace GW2Viewer::UI::Controls
{

struct VoiceButtonOptions
{
    bool Selectable = false;
    bool MenuItem = false;
    uint32 VariantIndex = 0;
};
Data::Encryption::Status VoiceButton(uint32 voiceID, VoiceButtonOptions const& options = { })
{
    scoped::WithID(voiceID);
    auto const status = G::Game.Voice.GetStatus(voiceID);
    static constexpr char const* VARIANT_NAMES[] { "Asura Male", "Asura Female", "Charr Male", "Charr Female", "Human Male", "Human Female", "Norn Male", "Norn Female", "Sylvari Male", "Sylvari Female" };
    auto const text = std::vformat(options.MenuItem ? "<c=#{}>{}{} ({})</c>##Play" : "<c=#{}>{}{}</c>##Play", std::make_format_args(
        GetStatusColor(status),
        GetVoiceStatusText(status),
        voiceID,
        VARIANT_NAMES[options.VariantIndex]));
    if ([&]
    {
        if (options.MenuItem)
            return I::MenuItem(text.c_str());
        if (options.Selectable)
            return I::Selectable(text.c_str());
        return I::Button(text.c_str());

    }())
        G::Game.Audio.PlayVoice(voiceID, { .Play = !I::GetIO().KeyAlt, .Export = I::GetIO().KeyAlt });

    return status;
}
std::optional<Data::Encryption::Status> TextVoiceButton(uint32 textID, VoiceButtonOptions const& options = { })
{
    scoped::WithID(textID);
    if (auto const variants = G::Game.Text.GetVariants(textID))
    {
        std::string text;
        for (auto const status : variants->GetStatuses())
            std::format_to(std::back_inserter(text), "<c=#{}>{}</c>", GetStatusColor(status), GetVoiceStatusText(status));

        auto const status = variants->GetStatus();
        std::format_to(std::back_inserter(text), "<c=#{}>Variant " ICON_FA_CHEVRON_DOWN "</c>##PlayVariant", GetStatusColor(status));
        if (options.MenuItem)
            I::MenuItem(text.c_str());
        else if (options.Selectable)
            I::Selectable(text.c_str());
        else
            I::Button(text.c_str());

        if (scoped::PopupContextItem(nullptr, ImGuiPopupFlags_MouseButtonLeft))
        {
            for (auto const& [index, variant] : variants->Voices | std::views::enumerate)
            {
                VoiceButtonOptions menuItemOptions = options;
                menuItemOptions.MenuItem = true;
                menuItemOptions.VariantIndex = index;
                VoiceButton(variant, menuItemOptions);
            }
        }

        return status;
    }

    if (auto const voice = G::Game.Text.GetVoice(textID))
        return VoiceButton(voice, options);

    return { };
}

}
