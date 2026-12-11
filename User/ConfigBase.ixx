export module GW2Viewer.User.ConfigBase;
export import GW2Viewer.Common.JSON;
import GW2Viewer.Common.Time;
import GW2Viewer.UI.Notifications;
import GW2Viewer.User.ConfigRegistry;
import std;

export namespace GW2Viewer::User
{

template<typename Config>
struct ConfigBase : ConfigRegistry::RegisteredConfig
{
    ConfigBase(std::string name, std::filesystem::path path) : m_name(std::move(name)), m_path(std::move(path)) { }

    bool Load() override;
    bool Save(bool crash = false) override;
    bool Backup(std::wstring_view suffix) override;

protected:
    std::string m_name;
    std::filesystem::path m_path;
};

template<typename Config>
bool ConfigBase<Config>::Load()
{
    if (m_path.has_parent_path())
        std::filesystem::create_directories(m_path.parent_path());

    auto contents = (std::stringstream() << std::ifstream(m_path).rdbuf()).str();
    if (contents.empty())
        return true;

    from_json(json::parse(contents, nullptr, false), *(Config*)this);
    AfterLoading();

    G::Notifications.AddTimed(1s, {
        .Type = UI::Notification::Types::Success,
        .Text = std::format("{} loaded.", m_name),
    });
    return true;
}

template<typename Config>
bool ConfigBase<Config>::Save(bool crash)
{
    BeforeSaving();

    auto savePath = m_path;
    if (crash)
        savePath.replace_filename(std::format(L"{}-crash-{:%F_%H-%M-%S}{}", savePath.stem().wstring(), Time::LocalNow(), savePath.extension().wstring()));

    if (savePath.has_parent_path())
        std::filesystem::create_directories(savePath.parent_path());

    std::ofstream file(savePath);
    if (!file.is_open())
    {
        G::Notifications.AddCloseable({
            .Type = UI::Notification::Types::Error,
            .Text = std::format("{} save failed:\nUnable to open {} for writing.", m_name, savePath.string()),
        });
        return false;
    }
    if (!(file << ordered_json(*(Config*)this).dump(2)))
    {
        G::Notifications.AddCloseable({
            .Type = UI::Notification::Types::Error,
            .Text = std::format("{} save failed:\nUnable to write data to {}.", m_name, savePath.string()),
        });
        return false;
    }

    G::Notifications.AddTimed(1s, {
        .Type = UI::Notification::Types::Success,
        .Text = std::format("{} saved.", m_name),
    });
    return true;
}

template<typename Config>
bool ConfigBase<Config>::Backup(std::wstring_view suffix)
{
    if (!exists(m_path))
        return false;

    auto backupPath = m_path;
    backupPath.replace_filename(std::format(L"{}-{}-{:%F_%H-%M-%S}{}", backupPath.stem().wstring(), suffix, Time::LocalNow(), backupPath.extension().wstring()));

    if (backupPath.has_parent_path())
        std::filesystem::create_directories(backupPath.parent_path());

    if (exists(backupPath))
    {
        G::Notifications.AddCloseable({
            .Type = UI::Notification::Types::Error,
            .Text = std::format("{} backup failed:\nFile {} already exists.", m_name, backupPath.string()),
        });
        return false;
    }

    try { copy(m_path, backupPath); }
    catch (...)
    {
        G::Notifications.AddCloseable({
            .Type = UI::Notification::Types::Error,
            .Text = std::format("{} backup failed.", m_name),
        });
        return false;
    }

    G::Notifications.AddTimed(1s, {
        .Type = UI::Notification::Types::Success,
        .Text = std::format("{} backed up to {}.", m_name, backupPath.string()),
    });
    return true;
}

}
