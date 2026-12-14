export module GW2Viewer.Data.Texture;
import GW2Viewer.Common;
import GW2Viewer.Common.Time;
import GW2Viewer.UI.ImGui;
import std;

export namespace GW2Viewer::Data::Texture
{

struct Texture
{
    Texture(ImTextureRef handle, uint32 width, uint32 height) : Handle(handle), Width(width), Height(height) { }
    ~Texture();

    Texture(Texture const&) = delete;
    Texture(Texture&&) = delete;
    Texture& operator=(Texture const&) = delete;
    Texture& operator=(Texture&&) = delete;

    ImTextureRef const Handle;
    uint32 const Width;
    uint32 const Height;
};

struct LoadTextureOptions
{
    std::span<byte const> DataSource;
    std::filesystem::path ExportPath;
    bool NoUnload = false;
    bool KeepPixelsOnCPU = false;
    bool BlockUntilLoaded = false; // Make sure the call comes from an async thread when using this
};

struct TextureEntry : std::enable_shared_from_this<TextureEntry>
{
    uint32 FileID;
    std::string Format;
    std::vector<byte> Data;
    uint32 Width = 0;
    uint32 Height = 0;
    LoadTextureOptions Options;

    enum class TextureLoadingStates
    {
        NotLoaded,
        Queued,
        Loading,
        Loaded,
        Error,
    };
    std::unique_ptr<Texture> Texture;
    TextureLoadingStates TextureLoadingState = TextureLoadingStates::NotLoaded;
    Time::PreciseDuration UnloadTimeout;
    Time::PrecisePoint UnloadTime = Time::FrameStart + 1h;

    void UpdateUnloadTime();
};

}
