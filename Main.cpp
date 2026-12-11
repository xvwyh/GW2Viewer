#include "Resource.h"
#include <imgui.h>
#include <imgui_impl_dx11.h>
#include <imgui_impl_win32.h>
#include <d3d11.h>
//#define DIRECTINPUT_VERSION 0x0800
//#include <dinput.h>
#include <tchar.h>

import GW2Viewer.Data.Game;
import GW2Viewer.Services.CrashHandler;
import GW2Viewer.Services.DragDrop;
import GW2Viewer.Services.Graphics;
import GW2Viewer.UI.Manager;
import GW2Viewer.User.ConfigRegistry;
import GW2Viewer.UI.ImGui.ImGuizmo;

void Render()
{
    using namespace GW2Viewer;

    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
    ImGuizmo::BeginFrame();

    G::Services::DragDrop.BeginFrame();

    G::UI.Update();

    G::Services::DragDrop.Render();

    // Rendering
    ImGui::Render();
    G::Services::Graphics.Clear();
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

    // Update and Render additional Platform Windows
    if (ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_ViewportsEnable)
    {
        ImGui::UpdatePlatformWindows();
        ImGui::RenderPlatformWindowsDefault();
    }
    G::Services::Graphics.Present();
}

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);
LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    using namespace GW2Viewer;

    if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam))
        return true;

    static bool windowResizing = false;
    switch (msg)
    {
    case WM_SIZE:
        if (wParam != SIZE_MINIMIZED)
            G::Services::Graphics.Resize({ LOWORD(lParam), HIWORD(lParam) });
        return 0;
    case WM_ENTERSIZEMOVE:
        InvalidateRect(hWnd, nullptr, true);
        windowResizing = true;
        break;
    case WM_EXITSIZEMOVE:
        windowResizing = false;
        break;
    case WM_PAINT:
        if (G::UI.IsLoaded())
        {
            Render();
            if (windowResizing)
                return 0;
        }
        break;
    case WM_SYSCOMMAND:
        if ((wParam & 0xfff0) == SC_KEYMENU) // Disable ALT application menu
            return 0;
        break;
    case WM_CLOSE:
        if (!User::ConfigRegistry::Save())
            return 0;
        break;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(hWnd, msg, wParam, lParam);
}

int WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nShowCmd)
{
    using namespace GW2Viewer;

    //CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    // Create application window
    WNDCLASSEX wc =
    {
        .cbSize = sizeof(WNDCLASSEX),
        .style = CS_CLASSDC,
        .lpfnWndProc = WndProc,
        .cbClsExtra = 0,
        .cbWndExtra = 0,
        .hInstance = hInstance,
        .hIcon = LoadIcon(hInstance, MAKEINTRESOURCE(IDI_ICON)),
        .hCursor = LoadCursor(nullptr, IDC_ARROW),
        .hbrBackground = nullptr,
        .lpszMenuName = nullptr,
        .lpszClassName = _T("GW2Viewer Window"),
        .hIconSm = LoadIcon(hInstance, MAKEINTRESOURCE(IDI_ICON)),
    };
    RegisterClassEx(&wc);
    HWND hwnd = CreateWindow(_T("GW2Viewer Window"), _T("GW2Viewer"), WS_OVERLAPPEDWINDOW, 100, 100, 1280, 800, NULL, NULL, wc.hInstance, NULL);

    if (!G::Services::Graphics.Start(hwnd))
        return false;

    // Show the window
    ShowWindow(hwnd, SW_SHOWDEFAULT);
    UpdateWindow(hwnd);

    // Setup Dear ImGui context
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();

    // Setup Dear ImGui style
    //ImGui::StyleColorsDark();
    ImGui::StyleColorsClassic();

    // Setup Platform/Renderer backends
    ImGui_ImplWin32_Init(hwnd);
    ImGui_ImplDX11_Init(G::Services::Graphics.Device, G::Services::Graphics.Context);

    User::ConfigRegistry::Load();
    G::UI.Load();
    G::Services::CrashHandler.Start();
    G::Services::DragDrop.Start(hwnd);

    // Main loop
    MSG msg;
    ZeroMemory(&msg, sizeof(msg));
    while (msg.message != WM_QUIT)
    {
        if (PeekMessage(&msg, NULL, 0U, 0U, PM_REMOVE))
        {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
            continue;
        }

        Render();

        if (GetForegroundWindow() != hwnd && !ImGui::GetIO().WantCaptureMouse)
            Sleep(100);
    }

    G::UI.Unload();
    //User::ConfigRegistry::Save();

    G::Game.Texture.StopLoading();

    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();

    G::Services::DragDrop.Stop();
    G::Services::Graphics.Stop();
    DestroyWindow(hwnd);
    UnregisterClass(_T("GW2Viewer Window"), wc.hInstance);

    //CoUninitialize();

    return 0;
}
