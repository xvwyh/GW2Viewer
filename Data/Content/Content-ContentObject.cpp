module;
#include <cassert>
#include <cwctype>

module GW2Viewer.Data.Content;
import GW2Viewer.Data.Content.Mangling;
import GW2Viewer.Data.Encryption;
import GW2Viewer.Services.ContentObjectDisplayFormat;
import GW2Viewer.User.Config;
import GW2Viewer.Utils.Encoding;

namespace GW2Viewer::Data::Content
{

void ContentObject::AddReference(ContentObject& target, Reference::Types type)
{
    if (Reference reference { &target, type }; !std::ranges::contains(OutgoingReferences, reference))
        OutgoingReferences.emplace_back(reference);
    if (Reference reference { this, type }; !std::ranges::contains(target.IncomingReferences, reference))
        target.IncomingReferences.emplace_back(reference);
}
void ContentObject::AddFileReference(uint32 fileID)
{
    if (!std::ranges::contains(OutgoingFileReferences, fileID))
        OutgoingFileReferences.emplace_back(fileID);
}

void ContentObject::Finalize() const
{
    if (Data.size() != UNINITIALIZED_SIZE)
        return;

    if (Data.size() == UNINITIALIZED_SIZE)
    {
        if (auto* name = GetName(); name)
        {
            if (auto* ptr = (byte const*)name->Name)
                if (ptr > Data.data() /*&& ptr < Data.data() + Data.size()*/)
                    Data = { Data.data(), ptr };

            if (auto* ptr = (byte const*)name->FullName)
                if (ptr > Data.data() /*&& ptr < Data.data() + Data.size()*/)
                    Data = { Data.data(), ptr };
        }
    }
    if (Data.size() == UNINITIALIZED_SIZE)
    {
        auto const itr = std::ranges::upper_bound(*ContentFileEntryBoundaries, ContentFileEntryOffset);
        assert(itr != ContentFileEntryBoundaries->end());
        Data = { Data.data(), Data.data() + (*itr - ContentFileEntryOffset) };
    }
    if (Data.size() == UNINITIALIZED_SIZE)
        Data = { Data.data(), 1 };
}

std::wstring* GetCustomName(ContentObject const& object)
{
    auto const itr = G::Config.ContentObjectNames.find(*object.GetGUID());
    return itr != G::Config.ContentObjectNames.end() && !itr->second.empty() ? &itr->second : nullptr;
}
bool IsCustomNameCorrect(ContentObject const& object, std::wstring_view custom)
{
    auto const name = object.GetName();
    return name && name->Name && name->Name->Pointer && MangleFullName(custom) == wcsrchr(name->Name->Pointer, L'.') + 1;
}

bool ContentObject::HasCustomName() const
{
    return GetCustomName(*this);
}

bool ContentObject::HasCorrectCustomName() const
{
    auto const custom = GetCustomName(*this);
    return custom && IsCustomNameCorrect(*this, *custom);
}

std::wstring ContentObject::GetDisplayName(QueryPurpose purpose) const
{
    auto const traits = NameQueryTraits::Get(purpose); // Local copy to avoid looking it up in the static array every time
    if (!(traits.RespectShowOriginalNamesConfig && G::Config.ShowOriginalNames))
    {
        // Use custom name if set
        if (auto const custom = traits.Custom ? GetCustomName(*this) : nullptr)
            return traits.Color ? std::format(L"<c=#{}>{}</c>", IsCustomNameCorrect(*this, *custom) ? L"CFC" : L"FCC", *custom) : *custom;

        // Use name from a designated symbol if enabled and available
        if (auto const& typeInfo = Type->GetTypeInfo(); traits.Field && (!typeInfo.DisplayFormat.empty() || !typeInfo.NameFields.empty()))
        {
            if (traits.DisplayFormat && !typeInfo.DisplayFormat.empty())
                if (auto const text = G::Services::ContentObjectDisplayFormat.Process(*this, purpose, typeInfo.DisplayFormat); !text.empty())
                    return Utils::Encoding::FromUTF8(text);

            auto [recursion, guard] = G::Services::ContentObjectDisplayFormat.GetRecursionGuard(*this);
            if (recursion)
                return recursion;

            bool wasEncrypted = false;
            for (auto const& field : typeInfo.NameFields)
            {
                for (auto& result : QuerySymbolData(*this, field))
                {
                    std::string value;
                    auto const symbolType = result.Symbol.GetType();
                    if (auto text = symbolType->GetDisplayText({ purpose, result }); !text.empty())
                        value = std::move(text);
                    else if (auto const content = symbolType->GetContent({ purpose, result }).value_or(nullptr))
                        value = Utils::Encoding::ToUTF8(content->GetDisplayName(purpose));

                    if (value == Encryption::EncryptedStatusText || value == Encryption::EncryptedStatusTextVoice)
                    {
                        wasEncrypted = true;
                        continue;
                    }

                    if (!value.empty())
                        return Utils::Encoding::FromUTF8(wasEncrypted ? Encryption::EncryptedStatusText + value : value);
                }
            }
        }
    }
    if (auto* name = GetName(); name && name->Name && name->Name->Pointer)
        return std::vformat(traits.Color ? L"<c=#FFC>{}</c>" : L"{}", std::make_wformat_args(name->Name->Pointer));
    if (auto* id = GetDataID())
        return std::vformat(traits.Color ? L"<c=#AAA><ID: 0x{:08X}></c>" : L"<ID: 0x{:08X}>", std::make_wformat_args(Type->Index << 22 | (*id & 0x3FFFFF)));
    if (auto* uid = GetUID(); uid && *uid)
        return std::vformat(traits.Color ? L"<c=#AAA><UID: 0x{:08X}></c>" : L"<UID: 0x{:08X}>", std::make_wformat_args(Type->Index << 22 | (*uid & 0x3FFFFF)));
    if (auto* guid = GetGUID())
        return std::vformat(traits.Color ? L"<c=#AAA><GUID: {}></c>" : L"<GUID: {}>", std::make_wformat_args(*guid));
    return std::vformat(traits.Color ? L"<c=#AAA><@0x{:016X}></c>" : L"<@0x{:016X}>", std::make_wformat_args((uintptr_t)Data.data()));
}

std::wstring ContentObject::GetFullDisplayName(QueryPurpose purpose) const
{
    if (auto* name = GetName(); name && name->FullName && name->FullName->Pointer && (!name->Name || !name->Name->Pointer || std::wstring_view(name->Name->Pointer) != name->FullName->Pointer))
        return name->FullName->Pointer;
    return Namespace
        ? std::vformat(NameQueryTraits::Get(purpose).Color ? L"<c=#8>{}.</c>{}" : L"{}.{}", std::make_wformat_args(Namespace->GetFullDisplayName(purpose), GetDisplayName(purpose)))
        : GetDisplayName(purpose);
}

std::wstring ContentObject::GetFullName() const
{
    if (auto* name = GetName())
    {
        if (name->FullName && name->FullName->Pointer)
            return name->FullName->Pointer;

        if (name->Name && name->Name->Pointer)
            return Namespace
                ? std::format(L"{}.{}", Namespace->Name, name->Name->Pointer)
                : name->Name->Pointer;
    }
    return { };
}

uint32 ContentObject::GetIcon() const
{
    if (!Type)
        return { };

    for (auto const& field : Type->GetTypeInfo().IconFields)
    {
        for (auto& result : QuerySymbolData(*this, field))
        {
            uint32 value = 0;
            auto const symbolType = result.Symbol.GetType();
            if (auto const icon = symbolType->GetIcon(result).value_or(0))
                value = icon;
            else if (auto const content = symbolType->GetContent(result).value_or(nullptr))
                value = content->GetIcon();

            if (value)
                return value;
        }
    }

    return { };
}

ContentObject const* ContentObject::GetMap() const
{
    if (!Type)
        return { };

    for (auto const& field : Type->GetTypeInfo().MapFields)
    {
        for (auto& result : QuerySymbolData(*this, field))
        {
            ContentObject const* value = nullptr;
            auto const symbolType = result.Symbol.GetType();
            if (auto const map = symbolType->GetMap(result).value_or(nullptr))
                value = map;
            else if (auto const content = symbolType->GetContent(result).value_or(nullptr))
                value = content->GetMap();

            if (value)
                return value;
        }
    }

    return this;
}

bool ContentObject::MatchesFilter(ContentFilter& filter) const
{
    if (!filter.IsFilteringObjects())
        return true;

    auto& result = filter.FilteredObjects[Index];
    if (result == ContentFilter::UNCACHED_RESULT)
    {
        ContentName const* name;
        GUID const* guid;
        uint32 const* id;
        std::wstring displayName;
        result =
            !filter ||
            std::ranges::any_of(Entries, std::bind_back(&ContentObject::MatchesFilter, std::ref(filter))) ||
            (!filter.Type || Type == filter.Type) &&
            (filter.NameSearch.empty()
                || (name = GetName(), name && name->Name && name->Name->Pointer && std::ranges::search(std::wstring_view(name->Name->Pointer), filter.NameSearch, std::ranges::equal_to(), std::towupper, std::towupper))
                || (displayName = GetDisplayName(QueryPurpose::Search), std::ranges::search(displayName, filter.NameSearch, std::ranges::equal_to(), std::towupper, std::towupper))) &&
            (!filter.GUIDSearch || (guid = GetGUID(), guid && *guid == *filter.GUIDSearch)) &&
            (!filter.UIDSearch || (id = GetUID(), id && *id >= filter.UIDSearch->first && *id <= filter.UIDSearch->second)) &&
            (!filter.DataIDSearch || (id = GetDataID(), id && *id >= filter.DataIDSearch->first && *id <= filter.DataIDSearch->second));
    }
    return result;
}

}
