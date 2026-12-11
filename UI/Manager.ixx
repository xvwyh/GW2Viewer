export module GW2Viewer.UI.Manager;
import GW2Viewer.Common;
import GW2Viewer.Data.Content;
import GW2Viewer.UI.ImGui;
import GW2Viewer.UI.Viewers.Viewer;
import std;

export namespace GW2Viewer::UI
{

class Manager
{
public:
    struct
    {
        ImFont* Default { };
        ImFont* DefaultLucide { };
        ImFont* Monospace { };
        ImFont* GameText { };
        ImFont* GameTextItalic { };
        ImFont* GameHeading { };
        ImFont* GameHeadingItalic { };
    } Fonts;
    struct
    {
        uint32 Transparency { };
        uint32 WindowShadow { };
    } Textures;

    struct
    {
    private:
        template<typename T>
        struct HoveredObjectData
        {
            T Object;
            ImGuiID ItemID;
            int LastAliveFrame;

            bool Is(T object) { return Object == object && LastAliveFrame + 1 >= I::GetFrameCount(); }
            bool IsNotLastItem(T object)
            {
                return Is(object) && (!I::IsItemHovered() || ItemID != I::GetItemID());
            }
            void SetLastItem(T object)
            {
                if (I::IsItemHovered())
                    *this = { object, I::GetItemID(), I::GetFrameCount() };
                else if (ItemID == I::GetItemID())
                    *this = { };
            }
        };

    public:
        HoveredObjectData<Data::Content::ContentObject const*> Object { };
        HoveredObjectData<Data::Content::ContentNamespace const*> Namespace { };
    } Hovered;

    bool IsLoaded() const { return m_loaded; }
    void Load();
    void Unload();

    void Update();

    std::string MakeDataLink(byte type, uint32 id);

    void Defer(std::function<void()>&& func) { std::scoped_lock lock(m_deferredMutex); m_deferred.emplace_back(std::move(func)); }

    template<typename T> requires std::is_base_of_v<Viewers::Viewer, T>
    auto GetCurrentViewer() const { return dynamic_cast<T*>(GetCurrentViewer()); }
    auto GetCurrentViewer() const { return m_currentViewer; }

    auto GetNewViewerID() { return m_nextViewerID++; }
    void AddViewer(std::unique_ptr<Viewers::Viewer>&& viewer) { m_viewers.emplace_back(std::move(viewer)); }
    template<typename T> requires std::is_base_of_v<Viewers::Viewer, T>
    T& ReplaceViewer(T& oldViewer, std::unique_ptr<T>&& newViewer)
    {
        if (auto itr = std::ranges::find(m_viewers, &oldViewer, [](auto const& ptr) { return ptr.get(); }); itr != m_viewers.end())
        {
            *itr = std::move(newViewer);

            if (m_currentViewer == &oldViewer)
                m_currentViewer = itr->get();

            return *(T*)itr->get();
        }
        return oldViewer;
    }

private:
    bool m_loaded = false;

    std::mutex m_deferredMutex;
    std::list<std::function<void()>> m_deferred;
    void ProcessDeferred()
    {
        std::scoped_lock lock(m_deferredMutex);
        while (!m_deferred.empty())
        {
            m_deferred.front()();
            m_deferred.pop_front();
        }
    }

    std::list<std::unique_ptr<Viewers::Viewer>> m_listViewers;
    std::list<std::unique_ptr<Viewers::Viewer>> m_viewers;
    std::list<std::unique_ptr<Viewers::Viewer>> m_viewersPendingDeletion;
    Viewers::Viewer* m_currentViewer = nullptr;
    uint32 m_nextViewerID = 0;
};

}

export namespace GW2Viewer::G { UI::Manager UI; }
