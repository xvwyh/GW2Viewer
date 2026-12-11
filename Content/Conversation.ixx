export module GW2Viewer.Content.Conversation;
import GW2Viewer.Common;
import GW2Viewer.Common.Time;
import GW2Viewer.Data.External.Types;
import GW2Viewer.Data.Game;
import GW2Viewer.UI.ImGui;
import GW2Viewer.Utils.Encoding;
import GW2Viewer.Utils.String;
import std;

export namespace GW2Viewer::Content
{

struct Conversation
{
    enum Completeness
    {
        COMPLETENESS_TRANSITION_TARGET_MISSING,
        COMPLETENESS_PRESUMABLY_MISSING,
        COMPLETENESS_TRANSITION_EXIT_TARGET_MISSING,
        COMPLETENESS_COMPLETE,
    };

    struct State
    {
        struct Transition
        {
            struct Target
            {
                int32 TargetStateID;
                uint32 Flags;

                auto operator<=>(Target const&) const = default;
            };

            int32 TransitionID;
            uint32 TextID;
            uint32 CostAmount;
            uint32 CostType;
            uint32 CostKarma;
            uint32 Diplomacy;
            uint32 Unk;
            uint32 Personality;
            uint32 Icon;
            uint32 SkillDefDataID;

            mutable std::set<Target> Targets;
            mutable Data::External::Encounter Encounter;

            Completeness GetCompleteness() const
            {
                if (Targets.empty())
                    return Icon == 14 ? COMPLETENESS_TRANSITION_EXIT_TARGET_MISSING : COMPLETENESS_TRANSITION_TARGET_MISSING;
                return COMPLETENESS_COMPLETE;
            }

            auto GetIdentity() const { return std::tie(TransitionID, TextID, CostAmount, CostType, CostKarma, Diplomacy, Unk, Personality, Icon, SkillDefDataID); }
            auto operator<=>(Transition const& other) const { return GetIdentity() <=> other.GetIdentity(); }
        };

        int32 StateID;
        uint32 TextID;
        uint32 SpeakerNameTextID;
        uint32 SpeakerPortraitOverrideFileID;
        uint32 Priority;
        uint32 Flags;
        uint32 Voting;
        uint32 Timeout;
        uint32 CostAmount;
        uint32 CostType;
        uint32 Unk;

        mutable std::set<Transition> Transitions;
        mutable std::set<Transition> ScriptedTransitions;
        mutable Data::External::Encounter Encounter;

        bool IsVoting() const { return Flags & 0x20; }
        bool IsStart() const { return Flags & 0x10; }
        bool IsExit() const { return Flags & 0x3; }

        Completeness GetCompleteness() const
        {
            if (Transitions.empty())
                return COMPLETENESS_COMPLETE;

            auto const completeness = std::ranges::min(Transitions | std::views::transform(&Transition::GetCompleteness));
            std::vector<int32> unique;
            unique.reserve(Transitions.size());
            std::ranges::unique_copy(Transitions | std::views::transform(&Transition::TransitionID), std::back_inserter(unique));
            if (unique.size() != std::ranges::max(unique) + 1 + (std::ranges::min(unique) == -1 ? 1 : 0))
                return std::min(completeness, COMPLETENESS_PRESUMABLY_MISSING);
            return completeness;
        }
        bool IsScriptedStateState() const { return /*!StateID &&*/ !TextID && !SpeakerNameTextID && Transitions.empty(); }

        auto GetIdentity() const { return std::tie(StateID, TextID, SpeakerNameTextID, SpeakerPortraitOverrideFileID, Priority, Flags, Voting, Timeout, CostAmount, CostType, Unk); }
        auto operator<=>(State const& other) const { return GetIdentity() <=> other.GetIdentity(); }
    };

    uint32 UID;

    mutable std::set<State> States;
    mutable Data::External::Encounter Encounter;

    Completeness GetCompleteness() const
    {
        if (States.empty())
            return COMPLETENESS_COMPLETE;

        auto const completeness = std::ranges::min(States | std::views::transform(&State::GetCompleteness));
        std::vector<int32> unique;
        unique.reserve(States.size());
        std::ranges::unique_copy(States | std::views::transform(&State::StateID), std::back_inserter(unique));
        if (unique.size() != std::ranges::max(unique) + 1 + (std::ranges::min(unique) == -1 ? 1 : 0))
            return std::min(completeness, COMPLETENESS_PRESUMABLY_MISSING);
        return completeness;
    }
    bool HasMultipleSpeakers() const
    {
        std::optional<std::wstring> first;
        return std::ranges::any_of(States | std::views::transform(&State::SpeakerNameTextID) | std::views::filter(std::identity()), [&](uint32 speakerNameTextID)
        {
            if (auto [string, status] = G::Game.Text.Get(speakerNameTextID); string)
            {
                if (first)
                    return *first != *string;
                first.emplace(*string);
            }
            return false;
        });
    }
    bool HasScriptedStart() const { return std::ranges::any_of(States, &State::IsScriptedStateState); }

    std::string StartingSpeakerName() const
    {
        std::string result;
        for (std::set<uint32> uniqueSpeakers; auto const speakerNameTextID : States | std::views::transform(&State::SpeakerNameTextID) | std::views::filter(std::identity()))
            if (uniqueSpeakers.emplace(speakerNameTextID).second)
                if (auto string = G::Game.Text.Get(speakerNameTextID).first)
                    result = std::format("{}{}{}", result, result.empty() ? "" : ", ", Utils::Encoding::ToUTF8(*string));
        return result;
    }
    std::string StartingStateText() const
    {
        std::string result;
        for (auto const& state : States | std::views::filter(&State::TextID))
            if (result.empty() || state.IsStart())
                if (auto string = G::Game.Text.Get(state.TextID).first)
                    if (result = Utils::Encoding::ToUTF8(*string); state.IsStart())
                        break;

        return Utils::String::SingleLined(result);
    }
};
std::map<uint32, struct Conversation> conversations;
std::shared_mutex conversationsLock;

}
