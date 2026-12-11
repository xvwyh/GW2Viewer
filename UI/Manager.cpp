module;
//#include <cpp-base64/base64.h>
#include <cstddef>

module GW2Viewer.UI.Manager;
import GW2Viewer.Common.Time;
import GW2Viewer.Content;
import GW2Viewer.Data.Encryption.Asset;
import GW2Viewer.Data.Encryption.RC4;
import GW2Viewer.Data.Game;
import GW2Viewer.Services.Export;
import GW2Viewer.Services.StartupLoading;
import GW2Viewer.UI.ImGui;
import GW2Viewer.UI.Notifications;
import GW2Viewer.UI.Viewers.ContentListViewer;
import GW2Viewer.UI.Viewers.ListViewer;
import GW2Viewer.UI.Viewers.MapLayoutViewer;
import GW2Viewer.UI.Viewers.StringListViewer;
import GW2Viewer.UI.Viewers.ViewerRegistry;
import GW2Viewer.UI.Windows.ArchiveIndex;
import GW2Viewer.UI.Windows.ContentIndex;
import GW2Viewer.UI.Windows.Demangle;
import GW2Viewer.UI.Windows.MigrateContentTypes;
import GW2Viewer.UI.Windows.MsgLog;
import GW2Viewer.UI.Windows.Notes;
import GW2Viewer.UI.Windows.Parse;
import GW2Viewer.UI.Windows.Settings;
import GW2Viewer.UI.Windows.Window;
import GW2Viewer.User.Config;
import GW2Viewer.User.ConfigRegistry;
import GW2Viewer.Utils.Base64;
import std;
import magic_enum;
#include "Macros.h"

namespace GW2Viewer::UI
{

void Manager::Load()
{
    std::filesystem::path const pathResources = "Resources";
    auto const pathFonts = pathResources / "Fonts";
    auto const pathTextures = pathResources / "Textures";

    ImGuiIO& io = I::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;
    io.ConfigErrorRecoveryEnableAssert = false;
    //io.ConfigWindowsMoveFromTitleBarOnly = true;
    io.ConfigDockingTransparentPayload = true;

    io.Fonts->AddFontDefault();
    auto loadFont = [&](std::filesystem::path const& filename, float size, std::string_view iconsFont = FONT_ICON_FILE_NAME_FAS, float iconsSize = 10.0f, ImVec2 iconsOffset = { })
    {
        static constexpr ImWchar faRanges[] { ICON_MIN_FA, ICON_MAX_FA, 0 };
        {
            ImFontConfig config;
            config.GlyphExcludeRanges = faRanges;
            io.Fonts->AddFontFromFileTTF((pathFonts / filename).string().c_str(), size, &config);
        }
        {
            ImFontConfig config;
            config.MergeMode = true;
            config.GlyphExcludeRanges = faRanges;
            io.Fonts->AddFontFromFileTTF((pathFonts / "NotoSansSC-Regular.ttf").string().c_str(), size, &config); // Fallback for Simplified Chinese
        }
        {
            ImFontConfig config;
            config.MergeMode = true;
            config.PixelSnapH = true;
            config.GlyphMinAdvanceX = iconsSize - iconsOffset.x;
            config.GlyphOffset = iconsOffset;
            return io.Fonts->AddFontFromFileTTF((pathFonts / iconsFont).string().c_str(), iconsSize, &config);
        }
    };
    Fonts.Default = loadFont("Roboto-Regular.ttf", 15.0f);
    Fonts.DefaultLucide = loadFont("Roboto-Regular.ttf", 15.0f, FONT_ICON_FILE_NAME_LC, 13.0f, { -3, 2 });
    Fonts.Monospace = loadFont("RobotoMono-Regular.ttf", 15.0f);
    Fonts.GameText = loadFont("trebuc.ttf", 14.725f);
    Fonts.GameTextItalic = loadFont("trebucit.ttf", 14.725f);
    Fonts.GameHeading = loadFont("menomonia.ttf", 18.0f);
    Fonts.GameHeadingItalic = loadFont("menomonia-italic.ttf", 18.0f);
    io.FontDefault = Fonts.Default;
    I::SetCurrentFont(Fonts.Default, Fonts.Default->LegacySize, 0.0f); // Hack to allow viewer constructors to use font size

    auto loadTexture = [&](std::filesystem::path const& filename)
    {
        return G::Game.Texture.Load(pathTextures / filename);
    };
    Textures.Transparency = loadTexture("Transparency.png");
    Textures.WindowShadow = loadTexture("WindowShadow.png");

    ImVec4* colors = I::GetStyle().Colors;
    colors[ImGuiCol_Text] = ImVec4(1.00f, 1.00f, 1.00f, 1.00f);
    colors[ImGuiCol_TextDisabled] = ImVec4(0.50f, 0.50f, 0.50f, 1.00f);
    colors[ImGuiCol_WindowBg] = ImVec4(0.10f, 0.10f, 0.10f, 1.00f);
    colors[ImGuiCol_ChildBg] = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    colors[ImGuiCol_PopupBg] = ImVec4(0.19f, 0.19f, 0.19f, 0.92f);
    colors[ImGuiCol_Border] = ImVec4(0.19f, 0.19f, 0.19f, 0.29f);
    colors[ImGuiCol_BorderShadow] = ImVec4(0.00f, 0.00f, 0.00f, 0.24f);
    colors[ImGuiCol_FrameBg] = ImVec4(0.05f, 0.05f, 0.05f, 0.54f);
    colors[ImGuiCol_FrameBgHovered] = ImVec4(0.19f, 0.19f, 0.19f, 0.54f);
    colors[ImGuiCol_FrameBgActive] = ImVec4(0.20f, 0.22f, 0.23f, 1.00f);
    colors[ImGuiCol_TitleBg] = ImVec4(0.00f, 0.00f, 0.00f, 1.00f);
    colors[ImGuiCol_TitleBgActive] = ImVec4(0.06f, 0.06f, 0.06f, 1.00f);
    colors[ImGuiCol_TitleBgCollapsed] = ImVec4(0.00f, 0.00f, 0.00f, 1.00f);
    colors[ImGuiCol_MenuBarBg] = ImVec4(0.14f, 0.14f, 0.14f, 1.00f);
    colors[ImGuiCol_ScrollbarBg] = ImVec4(0.05f, 0.05f, 0.05f, 0.54f);
    colors[ImGuiCol_ScrollbarGrab] = ImVec4(0.34f, 0.34f, 0.34f, 0.54f);
    colors[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.40f, 0.40f, 0.40f, 0.54f);
    colors[ImGuiCol_ScrollbarGrabActive] = ImVec4(0.56f, 0.56f, 0.56f, 0.54f);
    colors[ImGuiCol_CheckMark] = ImVec4(0.33f, 0.67f, 0.86f, 1.00f);
    colors[ImGuiCol_SliderGrab] = ImVec4(0.34f, 0.34f, 0.34f, 0.54f);
    colors[ImGuiCol_SliderGrabActive] = ImVec4(0.56f, 0.56f, 0.56f, 0.54f);
    colors[ImGuiCol_Button] = ImVec4(0.05f, 0.05f, 0.05f, 0.54f);
    colors[ImGuiCol_ButtonHovered] = ImVec4(0.19f, 0.19f, 0.19f, 0.54f);
    colors[ImGuiCol_ButtonActive] = ImVec4(0.20f, 0.22f, 0.23f, 1.00f);
    colors[ImGuiCol_Header] = ImVec4(0.00f, 0.00f, 0.00f, 0.52f);
    colors[ImGuiCol_HeaderHovered] = ImVec4(0.00f, 0.00f, 0.00f, 0.36f);
    colors[ImGuiCol_HeaderActive] = ImVec4(0.20f, 0.22f, 0.23f, 0.33f);
    colors[ImGuiCol_Separator] = ImVec4(0.28f, 0.28f, 0.28f, 0.29f);
    colors[ImGuiCol_SeparatorHovered] = ImVec4(0.44f, 0.44f, 0.44f, 0.29f);
    colors[ImGuiCol_SeparatorActive] = ImVec4(0.40f, 0.44f, 0.47f, 1.00f);
    colors[ImGuiCol_ResizeGrip] = ImVec4(0.28f, 0.28f, 0.28f, 0.29f);
    colors[ImGuiCol_ResizeGripHovered] = ImVec4(0.44f, 0.44f, 0.44f, 0.29f);
    colors[ImGuiCol_ResizeGripActive] = ImVec4(0.40f, 0.44f, 0.47f, 1.00f);
    colors[ImGuiCol_Tab] = ImVec4(0.00f, 0.00f, 0.00f, 0.52f);
    colors[ImGuiCol_TabHovered] = ImVec4(0.14f, 0.14f, 0.14f, 1.00f);
    colors[ImGuiCol_TabSelected] = ImVec4(0.20f, 0.20f, 0.20f, 0.36f);
    colors[ImGuiCol_TabSelectedOverline] = ImVec4(1.00f, 1.00f, 1.00f, 0.25f);
    colors[ImGuiCol_TabDimmed] = ImVec4(0.00f, 0.00f, 0.00f, 0.52f);
    colors[ImGuiCol_TabDimmedSelected] = ImVec4(0.14f, 0.14f, 0.14f, 1.00f);
    colors[ImGuiCol_DockingPreview] = ImVec4(1.00f, 1.00f, 1.00f, 0.10f);
    colors[ImGuiCol_DockingEmptyBg] = ImVec4(0.00f, 0.00f, 0.00f, 1.00f);
    colors[ImGuiCol_PlotLines] = ImVec4(1.00f, 0.00f, 0.00f, 1.00f);
    colors[ImGuiCol_PlotLinesHovered] = ImVec4(1.00f, 0.00f, 0.00f, 1.00f);
    colors[ImGuiCol_PlotHistogram] = ImVec4(1.00f, 0.00f, 0.00f, 1.00f);
    colors[ImGuiCol_PlotHistogramHovered] = ImVec4(1.00f, 0.00f, 0.00f, 1.00f);
    colors[ImGuiCol_TableHeaderBg] = ImVec4(0.00f, 0.00f, 0.00f, 0.52f);
    colors[ImGuiCol_TableBorderStrong] = ImVec4(0.00f, 0.00f, 0.00f, 0.52f);
    colors[ImGuiCol_TableBorderLight] = ImVec4(0.28f, 0.28f, 0.28f, 0.29f);
    colors[ImGuiCol_TableRowBg] = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
    colors[ImGuiCol_TableRowBgAlt] = ImVec4(1.00f, 1.00f, 1.00f, 0.03f);
    colors[ImGuiCol_TextSelectedBg] = ImVec4(0.20f, 0.22f, 0.23f, 1.00f);
    colors[ImGuiCol_DragDropTarget] = ImVec4(0.33f, 0.67f, 0.86f, 1.00f);
    colors[ImGuiCol_NavCursor] = ImVec4(1.00f, 0.00f, 0.00f, 1.00f);
    colors[ImGuiCol_NavWindowingHighlight] = ImVec4(1.00f, 1.00f, 1.00f, 0.50f);
    colors[ImGuiCol_NavWindowingDimBg] = ImVec4(0.00f, 0.00f, 0.00f, 0.75f);
    colors[ImGuiCol_ModalWindowDimBg] = ImVec4(0.00f, 0.00f, 0.00f, 0.75f);

    colors[ImGuiCol_PlotHistogram] = ImVec4(0.25f, 0.25f, 0.25f, 1.00f);
    colors[ImGuiCol_TreeLines] = ImVec4(0.25f, 0.25f, 0.25f, 1.00f);

    ImGuiStyle& style = I::GetStyle();
    style.WindowPadding = ImVec2(8.00f, 8.00f);
    style.FramePadding = ImVec2(5.00f, 2.00f);
    style.CellPadding = ImVec2(6.00f, 6.00f);
    style.ItemSpacing = ImVec2(6.00f, 6.00f);
    style.ItemInnerSpacing = ImVec2(6.00f, 6.00f);
    style.TouchExtraPadding = ImVec2(0.00f, 0.00f);
    style.IndentSpacing = 25;
    style.ScrollbarSize = 15;
    style.GrabMinSize = 10;
    style.WindowBorderSize = 1;
    style.ChildBorderSize = 1;
    style.PopupBorderSize = 1;
    style.FrameBorderSize = 1;
    style.TabBorderSize = 1;
    style.WindowRounding = 7;
    style.ChildRounding = 4;
    style.FrameRounding = 3;
    style.PopupRounding = 4;
    style.ScrollbarRounding = 9;
    style.GrabRounding = 3;
    style.LogSliderDeadzone = 4;
    style.TabRounding = 4;
    style.TabCloseButtonMinWidthUnselected = FLT_MAX;

    for (auto const name : { "Files", "Strings", "Content", "Conversations", "Events", "Vendors", "MapCinematics", "MysticForgeEntries", "Bookmarks" })
        m_listViewers.emplace_back(Viewers::ViewerRegistry::GetByName(name)->Constructor(m_nextViewerID++, false));

    for (auto const& viewer : m_listViewers)
        viewer->SetSelected = dynamic_cast<Viewers::StringListViewer*>(viewer.get());

    m_loaded = true;
}

void Manager::Unload()
{
    m_currentViewer = nullptr;
    m_viewers.clear();
    m_listViewers.clear();
}

void Manager::Update()
{
    Time::UpdateFrameTime();
    ProcessDeferred();

    static auto once = []
    {
        G::Windows::Settings.Accepted = !(G::Config.GameExePath.empty() || G::Config.GameDatPath.empty() || G::Config.LocalDatPath.empty());
        return true;
    }();

    static ImGuiID dockSpace = I::GetID("DockSpace");
    static bool resetDockSpace = !I::DockBuilderGetNode(dockSpace);
    static ImGuiWindowClass windowClassViewer;
    static ImGuiID left, center;
    I::DockSpaceOverViewport(dockSpace, nullptr, ImGuiDockNodeFlags_NoCloseButton);
    static bool dockSpaceInited = []
    {
        windowClassViewer.DockingAlwaysTabBar = true;

        auto node = I::DockBuilderGetNode(dockSpace);
        if (resetDockSpace)
            I::DockBuilderSplitNode(dockSpace, ImGuiDir_Left, 0.4f, &left, &center);
        else if (node->IsSplitNode() && node->SplitAxis == ImGuiAxis_X)
        {
            left = I::DockBuilderGetNode(dockSpace)->ChildNodes[0]->ID;
            center = I::DockBuilderGetNode(dockSpace)->ChildNodes[1]->ID;
        }
        else
            left = center = node->ID;
        return true;
    }();

    if (G::Config.ShowImGuiDemo)
    {
        I::SetNextWindowPos(ImVec2(500, 0), ImGuiCond_FirstUseEver);
        I::ShowDemoWindow(&G::Config.ShowImGuiDemo);
    }

    G::Windows::Notify(&Windows::Window::Update);
    if (!G::Windows::Settings.Accepted)
        return G::Windows::Settings.Show();

    if (scoped::MainMenuBar())
    {
        if (scoped::Menu("Config"))
        {
            if (I::MenuItem("Load"))
                User::ConfigRegistry::Load();
            if (I::MenuItem("Save"))
                User::ConfigRegistry::Save();
        }
        if (scoped::Menu("Viewers"))
        {
            using Viewer = Viewers::ViewerRegistry::RegisteredViewer;
            static auto viewers = []
            {
                std::vector<std::reference_wrapper<Viewer const>> viewers { std::from_range, Viewers::ViewerRegistry::GetRegistry() | std::views::filter(&Viewer::Constructor) };
                std::ranges::sort(viewers, [](Viewer const& a, Viewer const& b) { return std::string_view(a.Info.Name) < b.Info.Name; });
                return viewers;
            }();
            for (Viewer const& viewer : viewers)
            {
                if (I::MenuItem(std::format("<c=#8>New</c> {} <c=#8>Viewer</c>", viewer.Info.Title).c_str()))
                {
                    if (viewer.Info.Category == Viewers::Category::ListViewer)
                        m_listViewers.emplace_back(viewer.Constructor(m_nextViewerID++, false));
                    else
                        AddViewer(viewer.Constructor(m_nextViewerID++, false));
                }
            }
        }
        if (scoped::Menu("View"))
        {
            I::PushItemFlag(ImGuiItemFlags_AutoClosePopups, false);
            if (I::MenuItem("Show Original Names", nullptr, &G::Config.ShowOriginalNames))
                G::Viewers::Notify(&Viewers::ContentListViewer::ClearCache);
            if (I::MenuItem("Show Voice Decryption Status in Text", nullptr, &G::Config.UI.ShowVoiceDecryptionStatusInText))
                G::Viewers::Notify(&Viewers::ContentListViewer::ClearCache);
            I::MenuItem("Show <c=#CCF>Valid Raw Pointers</c>", nullptr, &G::Config.ShowValidRawPointers);
            I::MenuItem("Show Content Symbol <c=#8>Name</c> Before <c=#4>Type</c>", nullptr, &G::Config.ShowContentSymbolNameBeforeType);
            I::MenuItem("Display Content Layout As  " ICON_FA_FOLDER_TREE " Tree", nullptr, &G::Config.TreeContentStructLayout);
            I::MenuItem("Open ImGui Demo Window", nullptr, &G::Config.ShowImGuiDemo);
            I::MenuItem("Open Parse Window", nullptr, &G::Windows::Parse.GetShown());
            I::MenuItem("Open Demangle Window", nullptr, &G::Windows::Demangle.GetShown());
            I::MenuItem("Open Archive Index Window", nullptr, &G::Windows::ArchiveIndex.GetShown());
            I::MenuItem("Open Content Index Window", nullptr, &G::Windows::ContentIndex.GetShown());
            I::MenuItem("Open MsgLog Window", nullptr, &G::Windows::MsgLog.GetShown());
            I::MenuItem("Open Notes Window", nullptr, &G::Windows::Notes.GetShown());
            I::MenuItem("Open Settings Window", nullptr, &G::Windows::Settings.GetShown());
            I::PopItemFlag();
        }
        if (scoped::Menu("Language"))
        {
            I::PushItemFlag(ImGuiItemFlags_AutoClosePopups, false);
            for (auto const lang : magic_enum::enum_values<Language>())
                if (I::MenuItem(magic_enum::enum_name(lang).data(), nullptr, G::Config.Language == lang))
                    G::Config.Language = lang;
            I::PopItemFlag();
        }
        if (scoped::Menu("Tools"))
        {
            if (I::MenuItem("Export Content Files"))
                for (auto const fileID : G::Game.Content.GetFileIDs())
                    if (auto data = G::Game.Archive.GetFile(fileID); !data.empty())
                        G::Services::Export.Data(data, std::format(R"(Export\Game Content\cntc\{}\{}.cntc)", G::Game.Build, fileID));
            I::MenuItem("Migrate Content Types", nullptr, &G::Windows::MigrateContentTypes.GetShown());
        }
        I::Text("<c=#8>Gw2: %u</c>", G::Game.Build);
    }

    static ImGuiID needReselectCurrentViewerInDockID = 0;
    auto drawViewers = [this, reselectCurrentViewerInDockID = std::exchange(needReselectCurrentViewerInDockID, 0)](std::list<std::unique_ptr<Viewers::Viewer>>& viewers, ImGuiID defaultDock)
    {
        static constexpr bool debugDrawCurrent = false;

        std::unique_ptr<Viewers::Viewer> const* toRemove = nullptr;
        for (auto& viewer : viewers)
        {
            bool open = true;
            ImGuiID dock = defaultDock;
            if (defaultDock == center)
            {
                if (defaultDock == center && m_currentViewer && m_currentViewer->ImGuiWindow && m_currentViewer->ImGuiWindow->DockNode)
                    dock = m_currentViewer->ImGuiWindow->DockNode->ID;
            }
            I::SetNextWindowDockID(dock, ImGuiCond_Once);
            I::SetNextWindowClass(&windowClassViewer);
            bool const visible = I::Begin(std::format("{}{}###Viewer-{}", viewer->Title(), debugDrawCurrent && m_currentViewer == viewer.get() ? "<CURRENT>" : "", viewer->ID).c_str(), &open, viewer->SetSelected ? 0 : ImGuiWindowFlags_NoFocusOnAppearing);
            viewer->ImGuiWindow = I::GetCurrentWindow();
            if (viewer->SetAfterCurrent && I::GetWindowDockNode())
                if (m_currentViewer && m_currentViewer->ImGuiWindow && m_currentViewer->ImGuiWindow->DockNode == I::GetWindowDockNode())
                    if (auto tabBar = I::GetWindowDockNode()->TabBar)
                        if (auto currentViewerTab = I::TabBarFindTabByID(tabBar, I::GetWindowDockNode()->SelectedTabId))
                            if (auto viewerTab = I::TabBarFindTabByID(tabBar, viewer->ImGuiWindow->TabId))
                                if (int offset = I::TabBarGetTabOrder(tabBar, currentViewerTab) - I::TabBarGetTabOrder(tabBar, viewerTab) + 1)
                                    I::TabBarQueueReorder(tabBar, viewerTab, offset);

            if (open && defaultDock == center && (!m_currentViewer || I::IsWindowFocused(ImGuiHoveredFlags_ChildWindows) || reselectCurrentViewerInDockID && reselectCurrentViewerInDockID == viewer->ImGuiWindow->DockId) && viewer->ImGuiWindow->TabId == I::GetWindowDockNode()->SelectedTabId)
                m_currentViewer = viewer.get();

            viewer->Update();
            if (visible)
                viewer->Draw();
            I::End();

            if (!open)
                toRemove = &viewer;

            viewer->SetSelected = false;
            viewer->SetAfterCurrent = false;

        }
        if (toRemove)
        {
            if (m_currentViewer == toRemove->get())
            {
                m_currentViewer = nullptr;
                needReselectCurrentViewerInDockID = (*toRemove)->ImGuiWindow->DockId;
            }

            auto const itr = std::ranges::find(viewers, *toRemove);
            if ((*toRemove)->CanDelete())
                viewers.erase(itr);
            else
                m_viewersPendingDeletion.splice(m_viewersPendingDeletion.end(), viewers, itr);
        }
    };
    drawViewers(m_listViewers, left);
    drawViewers(m_viewers, center);
    std::erase_if(m_viewersPendingDeletion, [](std::unique_ptr<Viewers::Viewer> const& viewer)
    {
        viewer->Update();
        return viewer->CanDelete();
    });

    G::Notifications.Draw();
    G::Game.Texture.UploadToGPU();
    G::Services::StartupLoading.Run();
}

std::string Manager::MakeDataLink(byte type, uint32 id)
{
    switch (type)
    {
        case 2:
        {
#pragma pack(push, 1)
            struct
            {
                byte Type;
                byte Count;
                uint32 ID;
                byte Payload[4 + 4 + 4 + 8 + 8];
            } dataLink { type, 1, id };
#pragma pack(pop)
            static_assert(sizeof(dataLink) == 6 + 28);

            enum : uint32
            {
                HAS_SKIN            = 0x80000000,
                HAS_UPGRADE_1       = 0x40000000,
                HAS_UPGRADE_2       = 0x20000000,
                HAS_KEY_NAME        = 0x10000000,
                HAS_KEY_DESCRIPTION = 0x08000000,
            };

            uint32 payloadSize = 0;
            if (Data::Content::ContentObject const* item = G::Game.Content.GetByDataID(Content::ItemDef, id))
            {
                if (auto const key = G::Game.Encryption.GetTextKey((*item)["TextName"]); key && *key)
                {
                    dataLink.ID |= HAS_KEY_NAME;
                    *(uint64*)&dataLink.Payload[payloadSize] = *key;
                    payloadSize += sizeof(uint64);
                }
                if (auto const key = G::Game.Encryption.GetTextKey((*item)["TextDescription"]); key && *key)
                {
                    dataLink.ID |= HAS_KEY_DESCRIPTION;
                    *(uint64*)&dataLink.Payload[payloadSize] = *key;
                    payloadSize += sizeof(uint64);
                }
            }
            return std::format("[&{}]", Utils::Base64::Encode({ (char const*)&dataLink, offsetof(decltype(dataLink), Payload) + payloadSize }));
        }
        default:
        {
#pragma pack(push, 1)
            struct
            {
                byte Type;
                uint32 ID;
            } dataLink { type, id };
#pragma pack(pop)
            static_assert(sizeof(dataLink) == 5);
            return std::format("[&{}]", Utils::Base64::Encode({ (char const*)&dataLink, sizeof(dataLink) }));
        }
    }
}

}
