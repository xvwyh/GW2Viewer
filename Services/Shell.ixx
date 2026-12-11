module;
#include <Windows.h>
#include <shellapi.h>

export module GW2Viewer.Services.Shell;
import GW2Viewer.Utils.Encoding;
import std;

export namespace GW2Viewer::Services
{

struct Shell
{
    void OpenURL(std::wstring const& url) const { ShellExecute(nullptr, L"open", url.c_str(), nullptr, nullptr, SW_SHOW); }
    void OpenURL(std::string_view url) const { OpenURL(Utils::Encoding::FromUTF8(url)); }
    void OpenFile(std::filesystem::path const& path) const { OpenURL(path.wstring()); }
    void OpenFileFolder(std::filesystem::path const& path) const { OpenFolder(path.parent_path()); }
    void OpenFolder(std::filesystem::path const& path) const { OpenFile(path); }
};

}

export namespace GW2Viewer::G::Services { GW2Viewer::Services::Shell Shell; }
