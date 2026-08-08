module GW2Viewer.Data.Text.Manager;
import GW2Viewer.Data.Game;
import GW2Viewer.Data.Pack.PackFile;
import GW2Viewer.UI.Controls;
import GW2Viewer.UI.ImGui;
import GW2Viewer.UI.Windows.Settings;
import GW2Viewer.User.Config;
import magic_enum;
#include "Macros.h"

namespace GW2Viewer::Data::Text
{

static auto& Config = G::Config.UI;
inline static auto& SettingsSection = G::Windows::Settings.AddSection({
    .Name = "Text & Voice",
    .Category = UI::Windows::Settings::Category::General,
    .Draw = []
    {
        I::AlignTextToFramePadding();
        I::TextUnformatted("Current language:");
        I::SameLine();
        I::SetNextItemWidth(-FLT_MIN);
        UI::Controls::FilteredComboBox("##Language", G::Config.Language, magic_enum::enum_values<Language>());
        I::Checkbox("Show voice decryption status in text", &Config.ShowVoiceDecryptionStatusInText);

        I::Separator();
        {
            using enum User::Config::UI::TextVariantVoiceDecryptionStatusConsolidations;
            auto config = (int*)&Config.TextVariantVoiceDecryptionStatusConsolidation;
            I::TextWrapped("Text Variant Voice decryption status display:");
            I::RadioButton("Single icon with best status", config, (int)Best); I::SetItemTooltip("Shows as decrypted or unencrypted if at least one variant is decrypted or unencrypted");
            I::RadioButton("Single icon with worst status", config, (int)Worst); I::SetItemTooltip("Shows as encrypted if even one variant is encrypted");
            I::RadioButton("Separate icon for each unique voice variant", config, (int)Separate); I::SetItemTooltip("One of the following:\n - 1 icon - all variants are the same\n - 2 icons - Male, Female (any race)\n - 5 icons - Asura, Charr, Human, Norn, Sylvari (any sex)\n - 10 icons - Asura Male, Asura Female, Charr Male, ...");
            I::RadioButton("Separate icon for each voice variant", config, (int)All); I::SetItemTooltip("Always 10 icons:\n - Asura Male\n - Asura Female\n - Charr Male\n - Charr Female\n - Human Male\n - Human Female\n - Norn Male\n - Norn Female\n - Sylvari Male\n - Sylvari Female");
        }
        {
            using enum User::Config::UI::TextVariantVoiceDecryptionStatusMissingStrategies;
            auto config = (int*)&Config.TextVariantVoiceDecryptionStatusMissingStrategy;
            I::TextWrapped("If missing in current language:");
            I::RadioButton(std::format("Show <c=#{}>{}</c>", Encryption::GetStatusColor(Encryption::Status::Missing), Encryption::GetVoiceStatusText(Encryption::Status::Missing)).c_str(), config, (int)Missing);
            I::RadioButton(std::format("Show <c=#{}>{}</c> or <c=#{}>{}</c> based on encryption key availability (without checking correctness)", Encryption::GetStatusColor(Encryption::Status::Encrypted), Encryption::GetVoiceStatusText(Encryption::Status::Encrypted),Encryption::GetStatusColor(Encryption::Status::Decrypted), Encryption::GetVoiceStatusText(Encryption::Status::Decrypted)).c_str(), config, (int)KeyAvailability);
            I::RadioButton("Load and check all languages", config, (int)AllLanguages);
        }

        I::Separator();
        if (scoped::Table("##StatusLegend", 2, ImGuiTableFlags_NoSavedSettings | ImGuiTableFlags_SizingFixedFit))
        {
            I::TableNextColumn();
            I::TextUnformatted("Text status legend:");
            if (scoped::WithStyleVarY(ImGuiStyleVar_ItemSpacing, 0))
                for (auto const status : magic_enum::enum_values<Encryption::Status>())
                    I::Text("<c=#%s>%s%s</c> - %s",
                        status == Encryption::Status::Unencrypted ? "0" : "F",
                        Encryption::GetStatusText(status == Encryption::Status::Unencrypted ? Encryption::Status::Encrypted : status),
                        status == Encryption::Status::Missing ? " " : "",
                        magic_enum::enum_name(status).data());

            I::TableNextColumn();
            I::TextUnformatted("Voice status legend:");
            if (scoped::WithStyleVarY(ImGuiStyleVar_ItemSpacing, 0))
                for (auto const status : magic_enum::enum_values<Encryption::Status>())
                    I::Text("<c=#%s>%s</c> - %s",
                        Encryption::GetStatusColor(status),
                        Encryption::GetVoiceStatusText(status),
                        magic_enum::enum_name(status).data());
        }
    }
});

Encryption::Status Variants::GetStatus() const
{
    return std::ranges::fold_left(Voices, Encryption::Status::Missing, [](Encryption::Status value, uint32 voice)
    {
        auto const status = G::Game.Voice.GetStatus(voice);
        switch (Config.TextVariantVoiceDecryptionStatusConsolidation)
        {
            using enum User::Config::UI::TextVariantVoiceDecryptionStatusConsolidations;
            case Best:
                switch (status)
                {
                    using enum Encryption::Status;
                    case Missing: break;
                    case Unencrypted: return Unencrypted;
                    case Decrypted: if (value != Unencrypted) return Decrypted; break;
                    case Encrypted: if (value != Unencrypted && value != Decrypted) return Encrypted; break;
                }
                break;
            case Worst:
            case Separate:
            case All:
                switch (status)
                {
                    using enum Encryption::Status;
                    case Missing: break;
                    case Encrypted: return Encrypted;
                    case Decrypted: if (value != Encrypted) return Decrypted; break;
                    case Unencrypted: if (value != Encrypted && value != Decrypted) return Unencrypted; break;
                }
                break;
        }
        return value;
    });
}

boost::container::static_vector<Encryption::Status, Variants::MaxSize> Variants::GetStatuses() const
{
    auto getStatus = [](uint32 voice) { return G::Game.Voice.GetStatus(voice); };

    boost::container::static_vector<Encryption::Status, MaxSize> result;
    switch (Config.TextVariantVoiceDecryptionStatusConsolidation)
    {
        using enum User::Config::UI::TextVariantVoiceDecryptionStatusConsolidations;
        case Best:
        case Worst:
            result.emplace_back(GetStatus());
            break;
        case Separate:
        {
            if (std::ranges::all_of(Races | std::views::drop(1), [this](RaceVoices const& race) { return race.Male == Asura.Male; }) &&
                std::ranges::all_of(Races | std::views::drop(1), [this](RaceVoices const& race) { return race.Female == Asura.Female; }))
            {
                result.emplace_back(getStatus(Asura.Male));
                if (Asura.Male != Asura.Female)
                    result.emplace_back(getStatus(Asura.Female));
                break;
            }

            if (std::ranges::all_of(Races, [](RaceVoices const& race) { return race.Male == race.Female; }))
            {
                for (auto const& race : Races)
                    result.emplace_back(getStatus(race.Male));
                break;
            }

            for (auto const& race : Races)
            {
                result.emplace_back(getStatus(race.Male));
                result.emplace_back(getStatus(race.Female));
            }
            break;
        }
        case All:
            std::ranges::transform(Voices, std::back_inserter(result), getStatus);
            break;
    }
    return result;
}

void Manager::Load(Utils::Async::ProgressBarContext& progress)
{
    progress.Start("Loading text manifest");
    if (auto const file = G::Game.Archive.GetPackFile(110865))
    {
        if (auto const manifest = file->QueryChunk(fcc::txtm))
        {
            m_stringsPerFile = manifest["stringsPerFile"];
            for (auto const& language : manifest["languages"])
            {
                std::ranges::copy(language["filenames"], std::back_inserter(m_fileIDs[(Language)language.GetArrayIndex()]));
                if (auto const maxID = m_stringsPerFile * language["filenames[]"].GetArraySize(); m_maxID < maxID)
                    m_maxID = maxID;
            }
        }
    }

    progress.Start("Loading text variants");
    if (auto const file = G::Game.Archive.GetPackFile(198298))
        for (auto const& variant : file->QueryChunk(fcc::vari)["variants"])
            std::ranges::copy(variant["variantTextIds"], m_variants[variant["textId"]].Voices.begin());

    progress.Start("Loading text voices");
    if (auto const file = G::Game.Archive.GetPackFile(198300))
        for (auto const& voice : file->QueryChunk(fcc::txtv)["voices"])
            m_voices.emplace(voice["textId"], voice["voiceId"]);
}
void Manager::LoadLanguage(Language language, Utils::Async::ProgressBarContext& progress)
{
    if (m_languageLoaded[language])
        return;
    m_languageLoaded[language] = true;

    auto const& fileIDs = m_fileIDs[language];
    progress.Start(std::format("Loading strings files: {}", language), fileIDs.size());
    m_stringsFiles[language].reserve(fileIDs.size());
    for (auto const [fileIndex, fileID] : fileIDs | std::views::enumerate)
    {
        m_stringsFiles[language].emplace_back(G::Game.Archive.GetFile(fileID), language, fileIndex, m_stringsPerFile);
        ++progress;
    }
}
bool Manager::NeedsLanguage(Language language) const
{
    if (Config.TextVariantVoiceDecryptionStatusMissingStrategy == User::Config::UI::TextVariantVoiceDecryptionStatusMissingStrategies::AllLanguages)
        return true;

    return G::Config.Language == language;
}

Manager::StringsFile::TCache const& Manager::GetStringImpl(uint32 stringID)
{
    if (stringID >= m_maxID)
        return StringsFile::Missing;

    uint32 const fileIndex = stringID / m_stringsPerFile;
    uint32 const stringIndex = stringID % m_stringsPerFile;
    auto& files = m_stringsFiles[G::Config.Language];
    if (fileIndex >= files.size())
        return StringsFile::Missing;

    return files[fileIndex].Get(stringIndex, G::Game.Encryption.GetTextKey(stringID));
}

}
