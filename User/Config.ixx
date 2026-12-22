module;
#include "Utils/Scan.h"

export module GW2Viewer.User.Config;
import GW2Viewer.Common;
import GW2Viewer.Common.GUID;
import GW2Viewer.Common.Time;
import GW2Viewer.Common.Token64;
import GW2Viewer.Data.Composite.Const;
import GW2Viewer.Data.Content;
import GW2Viewer.User.ConfigBase;
import std;
#include "Macros.h"

export namespace GW2Viewer::User
{

struct Config : ConfigBase<Config>
{
    Config() : ConfigBase("Config", "config.json") { }

    template<typename T>
    struct Bookmark
    {
        Time::Point Time;
        T Value;

        NLOHMANN_DEFINE_TYPE_ORDERED_INTRUSIVE_WITH_DEFAULT(Bookmark
            , Time
            , Value
        )

        std::strong_ordering operator<=>(Bookmark const&) const = default;
    };

    std::string GameExePath;
    std::string GameDatPath;
    std::string LocalDatPath;
    std::string DecryptionKeysPath;
    Language Language = Language::English;

    struct UI
    {
        bool ShowVoiceDecryptionStatusInText = false;
        enum class TextVariantVoiceDecryptionStatusConsolidations
        {
            Best,
            Worst,
            Separate,
            All,
        } TextVariantVoiceDecryptionStatusConsolidation = TextVariantVoiceDecryptionStatusConsolidations::Best;
        enum class TextVariantVoiceDecryptionStatusMissingStrategies
        {
            Missing,
            KeyAvailability,
            AllLanguages,
        } TextVariantVoiceDecryptionStatusMissingStrategy = TextVariantVoiceDecryptionStatusMissingStrategies::Missing;

        struct Controls
        {
            struct FileButton
            {
                bool TooltipModelGrid = false;
                bool TooltipModelSkeleton = false;

                NLOHMANN_DEFINE_TYPE_ORDERED_INTRUSIVE_WITH_DEFAULT(FileButton
                    , TooltipModelGrid
                    , TooltipModelSkeleton
                )
            } FileButton;

            NLOHMANN_DEFINE_TYPE_ORDERED_INTRUSIVE_WITH_DEFAULT(Controls
                , FileButton
            )
        } Controls;

        struct Viewers
        {
            struct CompositeViewer
            {
                enum class Defaults
                {
                    Playable,
                    ImportFashion,
                    ImportArmorDisplay,
                    LoadPreset,
                };
                Defaults Default = Defaults::Playable;
                Race DefaultPlayableRace = Race::Human;
                Sex DefaultPlayableSex = Sex::Male;
                Race DefaultImportFashionRace = Race::Human;
                Sex DefaultImportFashionSex = Sex::Male;
                std::string DefaultImportFashionDataLink;
                std::string DefaultImportArmorDisplay;
                std::string DefaultLoadPresetName;
                bool ApplyOnSelect = false;
                bool BoneScalingTranslateRotate = false;

                struct Preset
                {
                    struct Color
                    {
                        float Brightness = 0.0f;
                        float Contrast = 1.0f;
                        float Hue = 0.0f;
                        float Saturation = 1.0f;
                        float Lightness = 1.0f;

                        NLOHMANN_DEFINE_TYPE_ORDERED_INTRUSIVE_WITH_DEFAULT(Color
                            , Brightness
                            , Contrast
                            , Hue
                            , Saturation
                            , Lightness
                        )

                        bool operator==(Color const&) const = default;
                    };
                    struct ComponentColor
                    {
                        uint32 ColorDefDataID = 0;
                        Color Color;

                        NLOHMANN_DEFINE_TYPE_ORDERED_INTRUSIVE_WITH_DEFAULT_OMITTED(ComponentColor
                            , ColorDefDataID
                            , Color
                        )

                        bool operator==(ComponentColor const&) const = default;
                    };
                    struct Component
                    {
                        Token64 CompositeToken;
                        uint32 ItemDefDataID = 0;
                        uint32 SkinDefDataID = 0;
                        std::array<ComponentColor, 4> Colors;

                        NLOHMANN_DEFINE_TYPE_ORDERED_INTRUSIVE_WITH_DEFAULT_OMITTED(Component
                            , CompositeToken
                            , ItemDefDataID
                            , SkinDefDataID
                            , Colors
                        )

                        bool operator==(Component const&) const = default;
                    };

                    Token64 RaceToken;
                    std::wstring BoneScale;
                    float Scale = 1.0f;
                    uint32 SkinStyle;
                    uint32 SkinPattern;
                    std::array<ComponentColor, 1> SkinColor;
                    std::array<ComponentColor, 1> SkinPatternColor;
                    std::array<ComponentColor, 1> EyeColor;
                    std::array<ComponentColor, 2> HairColor;
                    std::map<Data::Composite::ComponentType, Component> Components;

                    NLOHMANN_DEFINE_TYPE_ORDERED_INTRUSIVE_WITH_DEFAULT_OMITTED(Preset
                        , RaceToken
                        , BoneScale
                        , Scale
                        , SkinStyle
                        , SkinPattern
                        , SkinColor
                        , SkinPatternColor
                        , EyeColor
                        , HairColor
                        , Components
                    )
                };
                std::map<std::string, Preset> Presets;

                NLOHMANN_DEFINE_TYPE_ORDERED_INTRUSIVE_WITH_DEFAULT(CompositeViewer
                    , Default
                    , DefaultPlayableRace
                    , DefaultPlayableSex
                    , DefaultImportFashionRace
                    , DefaultImportFashionSex
                    , DefaultImportFashionDataLink
                    , DefaultImportArmorDisplay
                    , DefaultLoadPresetName
                    , ApplyOnSelect
                    , BoneScalingTranslateRotate

                    , Presets
                )
            } CompositeViewer;

            struct ContentListViewer
            {
                bool AutoExpandSearchResults = true;
                uint32 AutoExpandSearchMaxResults = 5;
                bool AutoOpenSearchResult = false;
                bool AutoOpenSearchResultInBackgroundTab = false;
                bool DrawTreeLines = true;
                bool DrawSeparatorsBetweenReleases = false;
                bool HorizontalScroll = false;
                bool HorizontalScrollAutoIndent = false;
                bool HorizontalScrollAutoContent = false;

                NLOHMANN_DEFINE_TYPE_ORDERED_INTRUSIVE_WITH_DEFAULT(ContentListViewer
                    , AutoExpandSearchResults
                    , AutoExpandSearchMaxResults
                    , AutoOpenSearchResult
                    , AutoOpenSearchResultInBackgroundTab
                    , DrawTreeLines
                    , DrawSeparatorsBetweenReleases
                    , HorizontalScroll
                    , HorizontalScrollAutoIndent
                    , HorizontalScrollAutoContent
                )
            } ContentListViewer;

            struct PackFileViewer
            {
                struct Model
                {
                    bool Grid = true;
                    bool Skeleton = true;

                    NLOHMANN_DEFINE_TYPE_ORDERED_INTRUSIVE_WITH_DEFAULT(Model
                        , Grid
                        , Skeleton
                    )
                } Model;

                NLOHMANN_DEFINE_TYPE_ORDERED_INTRUSIVE_WITH_DEFAULT(PackFileViewer
                    , Model
                )
            } PackFileViewer;

            NLOHMANN_DEFINE_TYPE_ORDERED_INTRUSIVE_WITH_DEFAULT(Viewers
                , CompositeViewer
                , ContentListViewer
                , PackFileViewer
            )
        } Viewers;

        struct Windows
        {
            struct ArchiveIndex
            {
                bool Backup = false;

                NLOHMANN_DEFINE_TYPE_ORDERED_INTRUSIVE_WITH_DEFAULT(ArchiveIndex
                    , Backup
                )
            } ArchiveIndex;

            NLOHMANN_DEFINE_TYPE_ORDERED_INTRUSIVE_WITH_DEFAULT(Windows
                , ArchiveIndex
            )
        } Windows;

        NLOHMANN_DEFINE_TYPE_ORDERED_INTRUSIVE_WITH_DEFAULT(UI
            , ShowVoiceDecryptionStatusInText
            , TextVariantVoiceDecryptionStatusConsolidation
            , TextVariantVoiceDecryptionStatusMissingStrategy

            , Controls
            , Viewers
            , Windows
        )
    } UI;

    struct Services
    {
        struct Export
        {
            bool ExportRawAlways = false;
            bool ExportRawIfNotConverted = true;
            bool ConvertTexture = true;
            bool ConvertSound = true;
            bool SkipExisting = false;

            NLOHMANN_DEFINE_TYPE_ORDERED_INTRUSIVE_WITH_DEFAULT(Export
                , ExportRawAlways
                , ExportRawIfNotConverted
                , ConvertTexture
                , ConvertSound
                , SkipExisting
            )
        } Export;

        NLOHMANN_DEFINE_TYPE_ORDERED_INTRUSIVE_WITH_DEFAULT(Services
            , Export
        )
    } Services;

    bool ShowImGuiDemo = false;
    bool ShowOriginalNames = false;
    bool ShowValidRawPointers = false;
    bool ShowContentSymbolNameBeforeType = false;
    bool TreeContentStructLayout = false;
    std::string Notes;
    std::wstring BruteforceDictionary;
    std::set<Bookmark<GUID>> BookmarkedContentObjects;
    std::map<uint32, std::map<int32, std::string>> ConversationScriptedStartSituations;

    std::map<uint32, Data::Content::TypeInfo> TypeInfo;
    std::map<std::string, Data::Content::TypeInfo::StructLayout> SharedTypes;
    std::map<std::string, Data::Content::TypeInfo::Enum, std::less<>> SharedEnums;
    std::map<std::wstring, std::wstring> ContentNamespaceNames;
    std::map<GUID, std::wstring> ContentObjectNames;
    uint32 LastNumContentTypes = 0;

    NLOHMANN_DEFINE_TYPE_ORDERED_INTRUSIVE_WITH_DEFAULT(Config
        , GameExePath
        , GameDatPath
        , LocalDatPath
        , DecryptionKeysPath
        , Language

        , UI

        , ShowImGuiDemo
        , ShowOriginalNames
        , ShowValidRawPointers
        , ShowContentSymbolNameBeforeType
        , TreeContentStructLayout
        , Notes
        , BruteforceDictionary
        , BookmarkedContentObjects
        , ConversationScriptedStartSituations

        , TypeInfo
        , SharedTypes
        , SharedEnums
        , ContentNamespaceNames
        , ContentObjectNames
        , LastNumContentTypes
    )

    void BeforeSaving() override
    {
        std::erase_if(ContentNamespaceNames, [](auto const& pair) { return pair.second.empty(); });
        std::erase_if(ContentObjectNames, [](auto const& pair) { return pair.second.empty(); });
    }
    void AfterLoading() override
    {
    }
};

}

export namespace GW2Viewer::G { User::Config Config; }
