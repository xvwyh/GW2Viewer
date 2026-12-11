module;
#include <Windows.h>
#include <shellapi.h>
#include <ShlObj.h>

export module GW2Viewer.Services.DragDrop;
import GW2Viewer.Common;
import GW2Viewer.UI.ImGui;
import std;
#include "Macros.h"

#pragma comment(lib, "Ole32.lib")
#pragma comment(lib, "Shell32.lib")

// Mostly LLM-generated

export namespace GW2Viewer::Services
{

struct DragDrop
{
    using Path = std::filesystem::path;
    using Paths = std::vector<Path>;
    using Bytes = std::vector<std::byte>;
    using Predicate = std::function<bool(Path const&)>;

    bool Start(HWND hwnd)
    {
        if (FAILED(OleInitialize(nullptr)))
            return false;

        if (m_hwnd)
            return m_hwnd == hwnd;

        if (!hwnd || !IsWindow(hwnd))
            return false;

        auto* target = new DropTarget(*this);
        if (FAILED(RegisterDragDrop(hwnd, target)))
        {
            target->Release();
            return false;
        }

        m_hwnd = hwnd;
        m_dropTarget = target;
        return true;
    }
    void Stop()
    {
        if (m_hwnd)
        {
            RevokeDragDrop(m_hwnd);
            m_hwnd = nullptr;
        }

        if (m_dropTarget)
        {
            m_dropTarget->Release();
            m_dropTarget = nullptr;
        }

        m_pendingDrop.reset();
        m_dropZones.clear();
        m_droppingFiles.clear();
        m_dropActive = false;

        CleanupTemporaryFile();

        OleUninitialize();
    }

    void BeginFrame()
    {
        m_dropZones.clear();
    }
    void Render() const
    {
        if (!m_dropActive || m_droppingFiles.empty())
            return;

        auto const hoveredZone = FindHoveredDropZone();
        constexpr ImVec2 offset { 2, 2 };
        for (auto const& zone : m_dropZones)
            zone.DrawList->AddRect(zone.Rect.Min + offset, zone.Rect.Max - offset, &zone == hoveredZone ? (zone.Test(m_droppingFiles) ? 0xC0FFFFFF : 0xC00000FF) : 0x40FFFFFF, I::GetStyle().FrameRounding, ImDrawFlags_RoundCornersAll, 2);
    }

    bool DragFile(Path const& path, char const* preview = "%s")
    {
        if (std::error_code ec; !std::filesystem::is_regular_file(path, ec) || ec)
            return false;

        return BeginExternalDrag(path, preview);
    }
    bool DragFile(Bytes const& contents, Path const& filename, char const* preview = "%s")
    {
        if (filename.empty() || filename.filename().empty())
            return false;

        if (!m_tempFile.empty())
            return false;

        return BeginExternalDrag(contents, filename, preview);
    }

    std::optional<Paths> AcceptFilesDropOnItem(Predicate predicate = { })
    {
        return AcceptFilesDrop(I::LastRect(), I::IsItemHovered(), DropTargetKind::Item, std::move(predicate), I::GetWindowDrawList());
    }
    std::optional<Paths> AcceptFilesDropOnWindow(Predicate predicate = { })
    {
        return AcceptFilesDrop(I::GetCurrentWindow()->InnerRect, I::IsWindowHovered(ImGuiHoveredFlags_ChildWindows), DropTargetKind::Window, std::move(predicate), I::GetWindowDrawList());
    }
    std::optional<Paths> AcceptFilesDropOnApplication(Predicate predicate = { })
    {
        return AcceptFilesDrop({ I::GetMainViewport()->Pos, I::GetMainViewport()->Pos + I::GetMainViewport()->Size }, I::GetIO().MouseHoveredViewport == I::GetMainViewport()->ID, DropTargetKind::Application, std::move(predicate), I::GetForegroundDrawList(I::GetMainViewport()));
    }

    std::optional<Path> AcceptFileDropOnItem(Predicate predicate = { })
    {
        if (auto files = AcceptFilesDropOnItem(std::move(predicate)))
            if (!files->empty())
                return std::move(files->front());
        return { };
    }
    std::optional<Path> AcceptFileDropOnWindow(Predicate predicate = { })
    {
        if (auto files = AcceptFilesDropOnWindow(std::move(predicate)))
            if (!files->empty())
                return std::move(files->front());
        return { };
    }
    std::optional<Path> AcceptFileDropOnApplication(Predicate predicate = { })
    {
        if (auto files = AcceptFilesDropOnApplication(std::move(predicate)))
            if (!files->empty())
                return std::move(files->front());
        return { };
    }

private:
    // Window
    HWND m_hwnd = nullptr;

    // DropZone
    enum class DropTargetKind
    {
        Item,
        Window,
        Application
    };
    struct DropZone
    {
        ImRect Rect;
        bool Hovered = false;
        DropTargetKind Kind;
        Predicate Predicate;
        ImDrawList* DrawList;

        bool Test(Paths const& paths) const
        {
            if (paths.empty())
                return false;

            if (!Predicate)
                return true;

            return std::ranges::any_of(paths, Predicate);
        }
    };
    std::vector<DropZone> m_dropZones;
    DropZone const* FindHoveredDropZone() const
    {
        for (auto const kind : { DropTargetKind::Item, DropTargetKind::Window, DropTargetKind::Application })
            for (auto const& zone : m_dropZones)
                if (zone.Kind == kind && zone.Hovered)
                    return &zone;

        return nullptr;
    }
    DropZone const* FindActiveDropZone() const
    {
        if (auto const zone = FindHoveredDropZone())
            if (zone->Test(m_droppingFiles))
                return zone;

        return nullptr;
    }

    // Drag
    struct FileDataObject : IDataObject
    {
        explicit FileDataObject(Path const& path)
        {
            auto const filename = path.wstring();
            auto const size = sizeof(DROPFILES) + (filename.size() + 2) * sizeof(wchar_t);

            m_data = GlobalAlloc(GHND | GMEM_SHARE, size);
            if (!m_data)
                return;

            auto* drop = (DROPFILES*)GlobalLock(m_data);

            if (!drop)
            {
                GlobalFree(m_data);
                m_data = nullptr;
                return;
            }

            drop->pFiles = sizeof(DROPFILES);
            drop->pt = { };
            drop->fNC = FALSE;
            drop->fWide = TRUE;

            auto* names = reinterpret_cast<wchar_t*>(reinterpret_cast<std::byte*>(drop) + sizeof(DROPFILES));

            std::memcpy(names, filename.c_str(), filename.size() * sizeof(wchar_t));

            names[filename.size()] = L'\0';
            names[filename.size() + 1] = L'\0';

            GlobalUnlock(m_data);
        }
        virtual ~FileDataObject()
        {
            if (m_data)
                GlobalFree(m_data);
        }

        bool IsValid() const { return m_data != nullptr; }

        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override
        {
            if (!ppv)
                return E_POINTER;

            *ppv = nullptr;

            if (riid == IID_IUnknown || riid == IID_IDataObject)
            {
                *ppv = (IDataObject*)this;
                AddRef();
                return S_OK;
            }

            return E_NOINTERFACE;
        }
        ULONG STDMETHODCALLTYPE AddRef() override { return ++m_refs; }
        ULONG STDMETHODCALLTYPE Release() override
        {
            if (--m_refs)
                return m_refs;

            delete this;
            return 0;
        }

        HRESULT STDMETHODCALLTYPE GetData(FORMATETC* format, STGMEDIUM* medium) override
        {
            if (!format || !medium)
                return E_POINTER;

            if (!Supports(*format))
                return DV_E_FORMATETC;

            auto const size = GlobalSize(m_data);
            auto const copy = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, size);
            if (!copy)
                return E_OUTOFMEMORY;

            auto const src = GlobalLock(m_data);
            auto const dst = GlobalLock(copy);
            if (!src || !dst)
            {
                if (src)
                    GlobalUnlock(m_data);

                if (dst)
                    GlobalUnlock(copy);

                GlobalFree(copy);
                return E_OUTOFMEMORY;
            }

            std::memcpy(dst, src, size);
            GlobalUnlock(copy);
            GlobalUnlock(m_data);

            medium->tymed = TYMED_HGLOBAL;
            medium->hGlobal = copy;
            medium->pUnkForRelease = nullptr;
            return S_OK;
        }
        HRESULT STDMETHODCALLTYPE QueryGetData(FORMATETC* format) override { return format && Supports(*format) ? S_OK : DV_E_FORMATETC; }
        HRESULT STDMETHODCALLTYPE GetDataHere(FORMATETC*, STGMEDIUM*) override { return E_NOTIMPL; }
        HRESULT STDMETHODCALLTYPE GetCanonicalFormatEtc(FORMATETC*, FORMATETC* out) override
        {
            if (out)
                out->ptd = nullptr;

            return E_NOTIMPL;
        }
        HRESULT STDMETHODCALLTYPE SetData(FORMATETC*, STGMEDIUM*, BOOL) override { return E_NOTIMPL; }
        HRESULT STDMETHODCALLTYPE EnumFormatEtc(DWORD direction, IEnumFORMATETC** enumerator) override
        {
            if (direction != DATADIR_GET)
                return E_NOTIMPL;

            FORMATETC format{};
            format.cfFormat = CF_HDROP;
            format.dwAspect = DVASPECT_CONTENT;
            format.lindex = -1;
            format.tymed = TYMED_HGLOBAL;

            return SHCreateStdEnumFmtEtc(1, &format, enumerator);
        }
        HRESULT STDMETHODCALLTYPE DAdvise(FORMATETC*, DWORD, IAdviseSink*, DWORD*) override { return OLE_E_ADVISENOTSUPPORTED; }
        HRESULT STDMETHODCALLTYPE DUnadvise(DWORD) override { return OLE_E_ADVISENOTSUPPORTED; }
        HRESULT STDMETHODCALLTYPE EnumDAdvise(IEnumSTATDATA**) override { return OLE_E_ADVISENOTSUPPORTED; }

    private:
        static bool Supports(FORMATETC const& format)
        {
            return format.cfFormat == CF_HDROP && format.tymed & TYMED_HGLOBAL && format.dwAspect == DVASPECT_CONTENT && format.lindex == -1;
        }

        std::atomic<ULONG> m_refs = 1;
        HGLOBAL m_data = nullptr;
    };
    struct DropSource : IDropSource
    {
        virtual ~DropSource() = default;

        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override
        {
            if (!ppv)
                return E_POINTER;

            *ppv = nullptr;

            if (riid == IID_IUnknown || riid == IID_IDropSource)
            {
                *ppv = (IDropSource*)this;
                AddRef();
                return S_OK;
            }

            return E_NOINTERFACE;
        }
        ULONG STDMETHODCALLTYPE AddRef() override { return ++m_refs; }
        ULONG STDMETHODCALLTYPE Release() override
        {
            if (--m_refs)
                return m_refs;

            delete this;
            return 0;
        }

        HRESULT STDMETHODCALLTYPE QueryContinueDrag(BOOL escapePressed, DWORD keyState) override
        {
            if (escapePressed)
                return DRAGDROP_S_CANCEL;

            if (!(keyState & MK_LBUTTON))
                return DRAGDROP_S_DROP;

            return S_OK;
        }
        HRESULT STDMETHODCALLTYPE GiveFeedback(DWORD) override
        {
            return DRAGDROP_S_USEDEFAULTCURSORS;
        }

    private:
        std::atomic<ULONG> m_refs = 1;
    };
    bool m_dragStarted = false;
    bool BeginExternalDrag(Path const& path, char const* preview = "%s")
    {
        if (scoped::DragDropSource(ImGuiDragDropFlags_SourceAllowNullID))
        {
            I::Text(preview, path.filename().string().c_str());

            if (!m_dragStarted)
            {
                m_dragStarted = true;
                PerformDrag(path);
                m_dragStarted = false;
            }
            return true;
        }
        return false;
    }
    bool BeginExternalDrag(Bytes const& contents, Path const& filename, char const* preview = "%s")
    {
        if (scoped::DragDropSource(ImGuiDragDropFlags_SourceAllowNullID))
        {
            I::Text(preview, filename.filename().string().c_str());

            if (!m_dragStarted)
            {
                m_dragStarted = true;
                if (CreateTemporaryFile(contents, filename))
                    PerformDrag(m_tempFile);

                CleanupTemporaryFile();
                m_dragStarted = false;
            }
            return true;
        }
        return false;
    }
    void PerformDrag(Path const& path)
    {
        auto* const data = new FileDataObject(path);
        if (!data->IsValid())
        {
            data->Release();
            return;
        }

        auto* const source = new DropSource();
        DWORD effect = DROPEFFECT_NONE;
        DoDragDrop(data, source, DROPEFFECT_COPY, &effect);
        data->Release();
        source->Release();

        I::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    }

    Path m_tempFile;
    bool CreateTemporaryFile(Bytes const& contents, Path const& filename)
    {
        wchar_t tempDirectory[MAX_PATH] { };
        wchar_t tempName[MAX_PATH] { };

        if (!GetTempPathW(MAX_PATH, tempDirectory))
            return false;

        if (!GetTempFileNameW(tempDirectory, L"drag", 0, tempName))
            return false;

        DeleteFileW(tempName);

        auto const directory = Path(tempName).parent_path();
        if (std::error_code ec; !std::filesystem::create_directory(directory, ec) || ec)
            return false;

        if (std::ofstream file(directory / filename.filename(), std::ios::binary); file && file.write((char const*)contents.data(), contents.size()) && (file.close(), file))
            return true;

        CleanupTemporaryFile();
        return false;
    }
    void CleanupTemporaryFile()
    {
        if (m_tempFile.empty())
            return;

        std::error_code ec;
        std::filesystem::remove(m_tempFile, ec);
        std::filesystem::remove(m_tempFile.parent_path(), ec);
        m_tempFile.clear();
    }

    // Drop
    struct DropTarget : IDropTarget
    {
        explicit DropTarget(DragDrop& owner) : m_owner(owner) { }
        virtual ~DropTarget() = default;

        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override
        {
            if (!ppv)
                return E_POINTER;

            *ppv = nullptr;

            if (riid == IID_IUnknown || riid == IID_IDropTarget)
            {
                *ppv = static_cast<IDropTarget*>(this);
                AddRef();
                return S_OK;
            }

            return E_NOINTERFACE;
        }
        ULONG STDMETHODCALLTYPE AddRef() override { return ++m_refs; }
        ULONG STDMETHODCALLTYPE Release() override
        {
            if (--m_refs)
                return m_refs;

            delete this;
            return 0;
        }

        HRESULT STDMETHODCALLTYPE DragEnter(IDataObject* object, DWORD keyState, POINTL point, DWORD* effect) override
        {
            I::GetIO().AddMousePosEvent((float)point.x, (float)point.y);

            if (!effect)
                return E_POINTER;

            *effect = DROPEFFECT_NONE;
            m_owner.m_droppingFiles.clear();
            m_owner.m_dropActive = false;

            if (!object || !HasFileDropFormat(object))
                return S_OK;

            m_owner.m_droppingFiles = GetFiles(object);
            if (m_owner.m_droppingFiles.empty())
                return S_OK;

            m_owner.m_dropActive = true;
            *effect = GetCurrentEffect();
            return S_OK;
        }
        HRESULT STDMETHODCALLTYPE DragOver(DWORD keyState, POINTL point, DWORD* effect) override
        {
            I::GetIO().AddMousePosEvent((float)point.x, (float)point.y);

            if (!effect)
                return E_POINTER;

            *effect = GetCurrentEffect();
            return S_OK;
        }
        HRESULT STDMETHODCALLTYPE DragLeave() override
        {
            m_owner.m_dropActive = false;
            m_owner.m_droppingFiles.clear();

            return S_OK;
        }
        HRESULT STDMETHODCALLTYPE Drop(IDataObject*, DWORD, POINTL, DWORD* effect) override
        {
            if (!effect)
                return E_POINTER;

            *effect = DROPEFFECT_NONE;

            if (!m_owner.m_dropActive)
                return S_OK;

            if (auto const zone = m_owner.FindActiveDropZone())
            {
                m_owner.m_pendingDrop.emplace(m_owner.m_droppingFiles, zone->Kind);
                *effect = DROPEFFECT_COPY;
            }

            m_owner.m_dropActive = false;
            m_owner.m_droppingFiles.clear();
            return S_OK;
        }

    private:
        std::atomic<ULONG> m_refs = 1;
        DragDrop& m_owner;

        static bool HasFileDropFormat(IDataObject* object)
        {
            FORMATETC format
            {
                .cfFormat = CF_HDROP,
                .dwAspect = DVASPECT_CONTENT,
                .lindex = -1,
                .tymed = TYMED_HGLOBAL,
            };
            return SUCCEEDED(object->QueryGetData(&format));
        }
        static Paths GetFiles(IDataObject* object)
        {
            FORMATETC format
            {
                .cfFormat = CF_HDROP,
                .dwAspect = DVASPECT_CONTENT,
                .lindex = -1,
                .tymed = TYMED_HGLOBAL,
            };
            STGMEDIUM medium { };

            if (FAILED(object->GetData(&format, &medium)))
                return { };

            auto paths = ExtractDroppedFiles((HDROP)medium.hGlobal);
            ReleaseStgMedium(&medium);
            return paths;
        }
        static Paths ExtractDroppedFiles(HDROP drop)
        {
            auto const count = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
            Paths paths;
            paths.reserve(count);
            for (UINT i = 0; i < count; ++i)
            {
                auto const length = DragQueryFileW(drop, i, nullptr, 0);
                if (std::wstring filename(length + 1, L'\0'); DragQueryFileW(drop, i, filename.data(), length + 1))
                {
                    filename.resize(length);
                    paths.emplace_back(std::move(filename));
                }
            }
            return paths;
        }

        DWORD GetCurrentEffect() const { return m_owner.m_dropActive && m_owner.FindActiveDropZone() ? DROPEFFECT_COPY : DROPEFFECT_NONE; }
    };
    DropTarget* m_dropTarget = nullptr;
    struct PendingDrop
    {
        Paths Paths;
        DropTargetKind Kind;
    };
    std::optional<PendingDrop> m_pendingDrop;
    bool m_dropActive = false;
    Paths m_droppingFiles;
    std::optional<Paths> AcceptFilesDrop(ImRect const& rect, bool hovered, DropTargetKind kind, Predicate predicate, ImDrawList* drawList)
    {
        m_dropZones.emplace_back(rect, hovered, kind, predicate, drawList);

        if (!m_pendingDrop || !hovered)
            return { };

        if (m_pendingDrop->Kind != kind)
            return { };

        Paths accepted;
        for (auto const& path : m_pendingDrop->Paths)
            if (!predicate || predicate(path))
                accepted.push_back(path);

        if (accepted.empty())
            return { };

        m_pendingDrop.reset();

        return accepted;
    }
};

}

export namespace GW2Viewer::G::Services { GW2Viewer::Services::DragDrop DragDrop; }
