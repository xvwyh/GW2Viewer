export module GW2Viewer.Data.Voice.Manager;
import GW2Viewer.Common;
import GW2Viewer.Data.Archive;
import GW2Viewer.Data.Encryption;
import GW2Viewer.Data.Pack.PackFile;
import GW2Viewer.Utils.Async.ProgressBarContext;
import std;

export namespace GW2Viewer::Data::Voice
{

class Manager
{
public:
    void Load(Utils::Async::ProgressBarContext& progress);

    bool WipeCache(uint32 voiceID);
    Encryption::Status GetStatus(uint32 voiceID);
    Encryption::Status GetStatus(uint32 voiceID, Language lang);
    std::span<byte const> Get(uint32 voiceID);
    std::span<byte const> Get(uint32 voiceID, Language lang);

private:
    std::recursive_mutex m_lock;
    uint32 m_voicesPerFile = 10;
    uint32 m_maxID = 0;
    std::unordered_map<Language, std::vector<Archive::File const*>> m_files;
    std::unordered_map<Language, std::vector<std::unique_ptr<Pack::PackFile>>> m_packFiles;
    std::unordered_map<Language, std::unordered_map<uint32, Encryption::Status>> m_statusCache;
};

}
