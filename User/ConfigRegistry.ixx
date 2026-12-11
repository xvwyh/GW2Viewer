export module GW2Viewer.User.ConfigRegistry;
import std;

export namespace GW2Viewer::User
{

struct ConfigRegistry
{
    struct RegisteredConfig
    {
        RegisteredConfig();
        virtual ~RegisteredConfig();
        virtual bool Load() = 0;
        virtual bool Save(bool crash = false) = 0;
        virtual bool Backup(std::wstring_view suffix) = 0;

    protected:
        virtual void BeforeSaving() { }
        virtual void AfterLoading() { }
    };

    static auto& GetRegistry()
    {
        static std::list<RegisteredConfig*> instance { };
        return instance;
    }

    static bool Load()
    {
        auto result = true;
        for (auto const& config : GetRegistry())
            result &= config->Load();
        return result;
    }
    static bool Save(bool crash = false)
    {
        auto result = true;
        for (auto const& config : GetRegistry())
            result &= config->Save(crash);
        return result;
    }
    static bool Backup(std::wstring_view suffix)
    {
        auto result = true;
        for (auto const& config : GetRegistry())
            result &= config->Backup(suffix);
        return result;
    }

    static void Register(RegisteredConfig* config) { GetRegistry().emplace_back(config); }
    static void Unregister(RegisteredConfig* config) { GetRegistry().remove(config); }
};

ConfigRegistry::RegisteredConfig::RegisteredConfig() { Register(this);}
ConfigRegistry::RegisteredConfig::~RegisteredConfig() { Unregister(this); }

}
