export module GW2Viewer.User.ContentIndex;
import GW2Viewer.Common;
import GW2Viewer.Common.GUID;
import GW2Viewer.Common.Time;
import GW2Viewer.Content;
import GW2Viewer.Data.Archive;
import GW2Viewer.Data.Content;
import GW2Viewer.Data.Game;
import GW2Viewer.User.Config;
import GW2Viewer.Utils.Encoding;
import GW2Viewer.Utils.Scan;
import GW2Viewer.Utils.String;
import std;
import magic_enum;

export namespace GW2Viewer::User
{

struct ContentIndex
{
    struct FileHeader
    {
        static constexpr byte CurrentVersion = 1;

        uint32 FourCC = std::byteswap('GW2V');
        uint32 FourCC2 = std::byteswap('CIDX');
        byte Version = CurrentVersion;
        byte Reserved0 = 0;
        byte Reserved1 = 0;
        byte Reserved2 = 0;
        uint32 GameBuild = 0;
        uint64 Timestamp = 0;
        uint32 Reserved3 = 0;
        uint32 Reserved4 = 0;
        uint32 NumTypes = 0;
        uint32 NumNamespaces = 0;
        uint32 NumObjects = 0;
        uint32 NumContentReferences = 0;
        uint32 NumFileReferences = 0;
        uint32 Reserved5 = 0;
        uint32 Reserved6 = 0;
        uint32 Reserved7 = 0;
    };
    struct ContentType;
    struct ContentNamespace;
    struct ContentObject;
    struct ContentReference;
    struct FileReference;
    struct Index
    {
        FileHeader Header;
        std::vector<ContentType> Types;
        std::vector<ContentNamespace> Namespaces;
        std::vector<ContentObject> Objects;
        std::vector<ContentReference> ContentReferences;
        std::vector<FileReference> FileReferences;

        ContentNamespace const& GetNamespaceRoot() const;
    };
    static_assert(sizeof(FileHeader) == 0x40);
    struct ContentType
    {
        int32 GUIDOffset = -1;
        int32 UIDOffset = -1;
        int32 DataIDOffset = -1;
        int32 NameOffset : 24 = -1;
        int32 TrackReferences : 8 = 0;
        char EnumName[64] { };
        char CustomName[64] { };

        std::string GetDisplayName(Index const& index) const
        {
            if (std::string customName = CustomName; !customName.empty())
                return customName;
            if (std::string enumName = EnumName; !enumName.empty())
                return enumName;
            return std::format("#{}", std::distance(index.Types.data(), this));
        }
    };
    static_assert(sizeof(ContentType) == 0x90);
    struct ContentNamespace
    {
        int32 ParentIndex : 24 = -1;
        int32 Domain : 8 = 0;
        char Name[6] { };
        char CustomName[54] { };

        ContentNamespace const* GetParent(Index const& index) const { return ParentIndex >= 0 ? &index.Namespaces.at(ParentIndex) : nullptr; }
        auto GetChildNamespaces(Index const& index) const
        {
            uint32 const myIndex = std::distance(index.Namespaces.data(), this);
            std::vector<ContentNamespace const*> result;
            for (auto const& ns : index.Namespaces)
                if (ns.ParentIndex == myIndex)
                    result.emplace_back(&ns);
            return result;
        }
        auto GetChildObjects(Index const& index) const
        {
            uint32 const myIndex = std::distance(index.Namespaces.data(), this);
            std::vector<ContentObject const*> result;
            for (auto const& object : index.Objects)
                if (object.NamespaceIndex == myIndex)
                    result.emplace_back(&object);
            return result;
        }
        std::string_view GetDisplayName() const
        {
            if (std::string_view customName = CustomName; !customName.empty())
                return customName;
            return Name;
        }
    };
    static_assert(sizeof(ContentNamespace) == 0x40);
    #pragma pack(push, 1)
    struct ContentReference
    {
        struct Reference
        {
            ContentObject const* Object;
            Data::Content::ContentObject::Reference::Types Type;
        };

        uint32 ObjectIndex : 28;
        uint32 Type : 4;

        Reference GetReference(Index const& index) const { return { &GetObject(index), GetType() }; }
        ContentObject const& GetObject(Index const& index) const { return index.Objects.at(ObjectIndex); }
        auto GetType() const { return (Data::Content::ContentObject::Reference::Types)Type; }
    };
    #pragma pack(pop)
    static_assert(sizeof(ContentReference) == 0x4);
    struct FileReference
    {
        uint32 FileID = 0;
    };
    static_assert(sizeof(FileReference) == 0x4);
    struct ContentObject
    {
        GUID GUID;
        uint32 TypeIndex = 0;
        uint32 UID = 0;
        uint32 DataID = 0;
        uint32 NamespaceIndex = 0;
        int32 RootIndex = -1;
        uint32 ContentReferencesStartIndex = 0;
        uint32 FileReferencesStartIndex = 0;
        uint16 ContentReferencesCount = 0;
        uint16 FileReferencesCount = 0;

        Data::Content::ContentObject const* GetContentObject() const { return G::Game.Content.GetByGUID(GUID); }
        ContentType const& GetType(Index const& index) const { return index.Types.at(TypeIndex); }
        ContentNamespace const& GetNamespace(Index const& index) const { return index.Namespaces.at(NamespaceIndex); }
        ContentObject const* GetRoot(Index const& index) const { return RootIndex >= 0 ? &index.Objects.at(RootIndex) : nullptr; }
        auto GetChildObjects(Index const& index) const
        {
            uint32 const myIndex = std::distance(index.Objects.data(), this);
            std::vector<ContentObject const*> result;
            for (auto const& object : index.Objects)
                if (object.RootIndex == myIndex)
                    result.emplace_back(&object);
            return result;
        }
        auto GetIncomingReferences(Index const& index) const
        {
            uint32 const myIndex = std::distance(index.Objects.data(), this);
            std::vector<ContentReference::Reference> result;
            for (auto const& object : index.Objects)
            {
                if (!object.ContentReferencesCount)
                    continue;

                for (ContentReference const& ref : std::span(index.ContentReferences.data() + object.ContentReferencesStartIndex, object.ContentReferencesCount))
                    if (ref.ObjectIndex == myIndex)
                        result.emplace_back(&object, ref.GetType());
            }
            return result;
        }
        auto GetOutgoingReferences(Index const& index) const
        {
            std::vector<ContentReference::Reference> result;
            for (ContentReference const& ref : std::span(index.ContentReferences.data() + ContentReferencesStartIndex, ContentReferencesCount))
                result.emplace_back(ref.GetReference(index));
            return result;
        }
        auto GetOutgoingFileReferences(Index const& index) const { return std::span(index.FileReferences.data() + FileReferencesStartIndex, FileReferencesCount); }
    };
    static_assert(sizeof(ContentObject) == 0x30);

    std::map<uint32, std::tuple<std::filesystem::path, std::optional<Index>>> IndexByBuild;
    void Enumerate()
    {
        for (auto const& entry : std::filesystem::directory_iterator(R"(User\ContentIndex)", std::filesystem::directory_options::follow_directory_symlink))
            if (entry.is_regular_file() && Utils::String::EqualsCI(entry.path().extension().string(), ".bin"))
                IndexByBuild.try_emplace(Utils::Scan::Single<uint32>(entry.path().stem().string(), 0), entry.path(), std::nullopt);
    }
    void Save(Data::Archive::Source const& source)
    {
        std::filesystem::path path = std::format(R"(User\ContentIndex\{}.bin)", G::Game.Build);
        if (exists(path))
            return;

        Index index;

        for (auto const type : G::Game.Content.GetTypes())
        {
            auto& saved = index.Types.emplace_back(ContentType {
                .GUIDOffset = type->GUIDOffset,
                .UIDOffset = type->UIDOffset,
                .DataIDOffset = type->DataIDOffset,
                .NameOffset = type->NameOffset,
                .TrackReferences = type->TrackReferences,
            });
            if (type->GetTypeInfo().ContentType != Content::None)
                magic_enum::enum_name(type->GetTypeInfo().ContentType).copy(saved.EnumName, std::size(saved.EnumName));
            if (!type->GetTypeInfo().Name.empty())
                type->GetTypeInfo().Name.copy(saved.CustomName, std::size(saved.CustomName));
        }
        for (auto const ns : G::Game.Content.GetNamespaces())
        {
            auto& saved = index.Namespaces.emplace_back(ContentNamespace {
                .ParentIndex = ns->Parent ? (int32)ns->Parent->Index : -1,
                .Domain = ns->Domain,
            });
            Utils::Encoding::ToUTF8(ns->Name).copy(saved.Name, 5);
            if (auto const itr = G::Config.ContentNamespaceNames.find(ns->GetFullName()); itr != G::Config.ContentNamespaceNames.end() && !itr->second.empty())
                Utils::Encoding::ToUTF8(itr->second).copy(saved.CustomName, std::size(saved.CustomName));
        }
        for (auto const object : G::Game.Content.GetObjects())
        {
            auto& saved = index.Objects.emplace_back(ContentObject {
                .GUID = *object->GetGUID(),
                .TypeIndex = object->Type->Index,
                .UID = object->GetUID() ? *object->GetUID() : 0,
                .DataID = object->GetDataID() ? *object->GetDataID() : 0,
                .NamespaceIndex = object->Namespace->Index,
                .RootIndex = object->Root ? (int32)object->Root->Index : -1,
                .ContentReferencesStartIndex = (uint32)index.ContentReferences.size(),
                .FileReferencesStartIndex = (uint32)index.FileReferences.size(),
                .ContentReferencesCount = 0,
                .FileReferencesCount = 0,
            });

            for (auto const& reference : object->OutgoingReferences)
            {
                index.ContentReferences.push_back({
                    .ObjectIndex = reference.Object->Index,
                    .Type = (uint32)std::to_underlying(reference.Type),
                });
                if (!++saved.ContentReferencesCount)
                    std::terminate();
            }
            for (auto const fileID : object->OutgoingFileReferences)
            {
                index.FileReferences.push_back({
                    .FileID = fileID,
                });
                if (!++saved.FileReferencesCount)
                    std::terminate();
            }
            if (!saved.ContentReferencesCount)
                saved.ContentReferencesStartIndex = 0;
            if (!saved.FileReferencesCount)
                saved.FileReferencesStartIndex = 0;
        }
        index.Header =
        {
            .GameBuild = G::Game.Build,
            .Timestamp = (uint64)Time::ToTimestamp(last_write_time(source.Path)),
            .NumTypes = (uint32)index.Types.size(),
            .NumNamespaces = (uint32)index.Namespaces.size(),
            .NumObjects = (uint32)index.Objects.size(),
            .NumContentReferences = (uint32)index.ContentReferences.size(),
            .NumFileReferences = (uint32)index.FileReferences.size(),
        };

        create_directories(path.parent_path());
        std::ofstream file(path, std::ios::binary);
        file.write((char const*)&index.Header, sizeof(FileHeader));
        file.write((char const*)index.Types.data(), index.Types.size() * sizeof(ContentType));
        file.write((char const*)index.Namespaces.data(), index.Namespaces.size() * sizeof(ContentNamespace));
        file.write((char const*)index.Objects.data(), index.Objects.size() * sizeof(ContentObject));
        file.write((char const*)index.ContentReferences.data(), index.ContentReferences.size() * sizeof(ContentReference));
        file.write((char const*)index.FileReferences.data(), index.FileReferences.size() * sizeof(FileReference));
        Enumerate();
    }
    Index const* Get(uint32 build)
    {
        auto const itr = IndexByBuild.find(build);
        if (itr == IndexByBuild.end())
            return nullptr;

        auto&& [_, optional] = itr->second;
        if (!optional)
            return nullptr;

        return &*optional;
    }
    Index const* Load(uint32 build)
    {
        Enumerate();
        auto const itr = IndexByBuild.find(build);
        if (itr == IndexByBuild.end())
            return nullptr;

        auto&& [path, optional] = itr->second;
        auto& index = optional.emplace();

        std::ifstream file(path, std::ios::binary);
        file.read((char*)&index.Header, sizeof(FileHeader));
        index.Types.resize(index.Header.NumTypes);
        index.Namespaces.resize(index.Header.NumNamespaces);
        index.Objects.resize(index.Header.NumObjects);
        index.ContentReferences.resize(index.Header.NumContentReferences);
        index.FileReferences.resize(index.Header.NumFileReferences);
        file.read((char*)index.Types.data(), index.Types.size() * sizeof(ContentType));
        file.read((char*)index.Namespaces.data(), index.Namespaces.size() * sizeof(ContentNamespace));
        file.read((char*)index.Objects.data(), index.Objects.size() * sizeof(ContentObject));
        file.read((char*)index.ContentReferences.data(), index.ContentReferences.size() * sizeof(ContentReference));
        file.read((char*)index.FileReferences.data(), index.FileReferences.size() * sizeof(FileReference));
        return &index;
    }
};

ContentIndex::ContentNamespace const& ContentIndex::Index::GetNamespaceRoot() const
{
    for (auto const& ns : Namespaces)
        if (ns.ParentIndex == -1)
            return ns;

    std::terminate();
}

}

export namespace GW2Viewer::G
{
User::ContentIndex ContentIndex;
}
