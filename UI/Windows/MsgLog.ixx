export module GW2Viewer.UI.Windows.MsgLog;
import GW2Viewer.Common;
import GW2Viewer.Common.GUID;
import GW2Viewer.Common.Time;
import GW2Viewer.Common.Token32;
import GW2Viewer.Common.Token64;
import GW2Viewer.Data.Game;
import GW2Viewer.Services.DragDrop;
import GW2Viewer.UI.ImGui;
import GW2Viewer.UI.Windows.Window;
import GW2Viewer.User.ConfigBase;
import GW2Viewer.Utils;
import GW2Viewer.Utils.Encoding;
import GW2Viewer.Utils.Enum;
import GW2Viewer.Utils.Format;
import GW2Viewer.Utils.Visitor;
import std;
import directxtk;
import magic_enum;
import <Windows.h>;
#include "Macros.h"

DirectX::SimpleMath::Vector2; // Workaround for MSVC bug

export namespace GW2Viewer::UI::Windows
{

struct MsgLog : Window
{
    using GenID = uint32;
    using ChannelID = uint16;
    using TypeID = uint16;
    using MsgID = uint16;
    using MsgSTSID = uint32;
    using GameBuild = uint32;
    enum class Protocol : byte
    {
        Cli2Game = 0,
        Cli2Auth = 3,
        // Cli2PortalAuth?
        // Srv2PvpSchedule
    };
    enum class FieldType : uint16
    {
        End,
        MsgID,
        Byte,
        Word,
        Dword,
        Qword,
        Float,
        Float2,
        Float3,
        Float4,
        Point,
        GUID,
        SocketAddress,
        String,
        CString,
        Optional,
        ArrayFixed,
        ArrayVarSmall,
        ArrayVarLarge,
        BufferFixed,
        BufferVarSmall,
        BufferVarLarge,
        SrvAlign,
        DwordUncompressed,
        SrvEnd,
        Token32,
        Token64,
    };

    #pragma pack(push, 1)
    template<typename T>
    struct Iterator
    {
        using iterator_concept  = std::forward_iterator_tag;
        using iterator_category = std::forward_iterator_tag;
        using value_type        = T;
        using difference_type   = std::ptrdiff_t;
        using pointer           = T const*;
        using reference         = T const&;

        pointer Ptr = nullptr;

        reference operator*() const { return *Ptr; }
        pointer operator->() const { return Ptr; }

        Iterator& operator++()
        {
            Ptr = (pointer)((byte const*)Ptr + Ptr->GetByteSize());
            return *this;
        }

        Iterator operator++(int)
        {
            auto copy = *this;
            ++*this;
            return copy;
        }

        friend bool operator==(Iterator const&, Iterator const&) = default;
    };
    template<typename T>
    struct Array
    {
        uint32 Count;

        auto data() const { return (T const*)&this[1]; }
        auto begin() const { return Iterator { data() }; }
        auto end() const { return std::next(begin(), Count); }
        T const& operator[](size_t index) const { return *std::next(begin(), index); }

        size_t GetElementsByteSize() const { return std::ranges::fold_left(*this, 0z, [](size_t size, T const& element) { return size + element.GetByteSize(); }); }
        size_t GetByteSize() const { return sizeof(*this) + GetElementsByteSize(); }
    };

    struct Parsed;
    struct PackField;
    using PackType = Array<PackField>;
    using PackTypes = Array<PackType>;
    struct PackField
    {
        FieldType Type;
        uint16 Param[2];
        TypeID RefTypeIndex;

        PackType const& GetRefType(PackTypes const& refTypes) const { return refTypes[RefTypeIndex - 1]; }

        size_t GetByteSize() const { return sizeof(*this); }
    };
    struct PackTarget
    {
        ChannelID Channel;
        uint16 DispatchType;
        uint32 Dispatch;
        uint16 DefSize;
        uint16 MaxSize;
        PackType Type;

        size_t GetByteSize() const { return sizeof(*this) + Type.GetElementsByteSize(); }
    };
    struct PackProtocol
    {
        Protocol Protocol;
        byte Unk;
        uint16 MaxMessageSize;
        MsgID SendTargetsCount;
        MsgID RecvTargetsCount;
        PackTarget Targets[];

        PackTarget const& GetSendTarget(MsgID msgId) const { return *std::next(Iterator { Targets }, msgId) ; }
        PackTarget const& GetRecvTarget(MsgID msgId) const { return *std::next(Iterator { Targets }, SendTargetsCount + msgId); }
        auto GetSendTargets() const { return std::views::counted(Iterator { Targets }, SendTargetsCount); }
        auto GetRecvTargets() const { return std::views::counted(std::next(Iterator { Targets }, SendTargetsCount), RecvTargetsCount); }
        auto GetTargets()     const { return std::views::counted(Iterator { Targets }, SendTargetsCount + RecvTargetsCount); }

        size_t GetByteSize() const { return sizeof(*this) + std::ranges::fold_left(GetTargets(), 0z, [](size_t size, PackTarget const& element) { return size + element.GetByteSize(); }); }
    };
    using PackProtocols = Array<PackProtocol>;
    struct PackChannelMsgs
    {
        uint16 SendMsgsCount;
        uint16 RecvMsgsCount;
        MsgID Msgs[];

        auto GetSendMsgs() const { return std::span(Msgs, SendMsgsCount); }
        auto GetRecvMsgs() const { return std::span(Msgs + SendMsgsCount, RecvMsgsCount); }
        auto GetMsgs()     const { return std::span(Msgs, SendMsgsCount + RecvMsgsCount); }

        size_t GetByteSize() const { return sizeof(*this) + sizeof(MsgID) * (SendMsgsCount + RecvMsgsCount); }
    };
    struct PackChannel
    {
        ChannelID Channel;
        Array<PackChannelMsgs> Msgs;

        size_t GetByteSize() const { return sizeof(*this) + Msgs.GetElementsByteSize(); }
    };
    struct PackProtocolChannel
    {
        Protocol Protocol;
        byte Unk;
        Array<PackChannel> Channels;

        size_t GetByteSize() const { return sizeof(*this) + Channels.GetElementsByteSize(); }
    };
    using PackProtocolChannels = Array<PackProtocolChannel>;
    struct PackSTS
    {
        uint32 DefArray;
        uint32 DefSize;
        uint32 MaxSize;
        PackType Type;

        size_t GetByteSize() const { return sizeof(*this) + Type.GetElementsByteSize(); }
    };
    using PackSTSs = Array<PackSTS>;
    struct TimeSync
    {
        uint64 Timestamp;
        uint32 TimeZoneOffset;
    using PackProtocolChannels = Array<PackProtocolChannel>;
    };
    #pragma pack(pop)

    template<typename T>
    static T const& Consume(byte const*& p) { return *((T const*&)p)++; }
    template<typename T>
    static T const& Read(byte const* p) { return Consume<T>(p); }
    template<typename T>
    static T ConsumeCompressed(byte const*& p)
    {
        T val = 0;
        uint32 shift = 0;
        byte b;
        do
        {
            b = *p++;
            val |= T(b & 0x7F) << shift;
            shift += 7;
        }
        while (b & 0x80);
        return val;
    }
    template<typename T>
    static T ReadCompressed(byte const* p) { return ConsumeCompressed<T>(p); }
    struct Msg
    {
        enum class Type : byte
        {
            Recv,
            Send,
            RecvSTS,
            SendSTS,
            TimeSync,
        };
        struct Parsed
        {
            struct Header { };
            struct Msg : Header
            {
                Time::Duration TimeOffset;
            };
            struct Recv : Msg
            {
                PackTarget const& GetTarget(MsgLog::Parsed const& log, Parsed const& msg) const { return log.GetProtocol(msg.Protocol).GetRecvTarget(msg.GetMsgID()); }
                PackType const& GetType(MsgLog::Parsed const& log, Parsed const& msg) const { return GetTarget(log, msg).Type; }
                PackTypes const& GetRefTypes(MsgLog::Parsed const& log, Parsed const& msg) const { return *log.RefTypes; }
            };
            struct Send : Msg
            {
                PackTarget const& GetTarget(MsgLog::Parsed const& log, Parsed const& msg) const { return log.GetProtocol(msg.Protocol).GetSendTarget(msg.GetMsgID()); }
                PackType const& GetType(MsgLog::Parsed const& log, Parsed const& msg) const { return GetTarget(log, msg).Type; }
                PackTypes const& GetRefTypes(MsgLog::Parsed const& log, Parsed const& msg) const { return *log.RefTypes; }
            };
            struct MsgSTS : Msg
            {
                MsgSTSID MsgSTSID = 0;
                PackType const* Type;
                PackTypes const* RefTypes;

                PackType const& GetType(MsgLog::Parsed const& log, Parsed const& msg) const { return Type ? *Type : *log.GetSTS(MsgSTSID).Type; }
                PackTypes const& GetRefTypes(MsgLog::Parsed const& log, Parsed const& msg) const { return RefTypes ? *RefTypes : *log.GetSTS(MsgSTSID).RefTypes; }
            };
            struct RecvSTS : MsgSTS { };
            struct SendSTS : MsgSTS { };
            struct TimeSync : Header
            {
                Time::Point Timestamp;
                Time::Secs TimeZoneOffset;
            };

            struct Object
            {
                #pragma pack(push, 1)
                using Byte = byte;
                using Word = uint16;
                using Dword = uint32;
                using Qword = uint64;
                using Float = float;
                using Float2 = Vector2;
                using Float3 = Vector3;
                using Float4 = Vector4;
                struct Point { Vector3 Position; uint32 SectionID; };
                using GUID = GUID;
                struct SocketAddress { uint16 Family, Port; uint32 FlowInfo; byte Address[16]; uint32 ScopeID; };
                using String = std::wstring_view;
                using CString = std::string_view;
                using Optional = std::unique_ptr<Object>; // TODO: Replace with std::indirect<Object>
                using Array = std::vector<Object>;
                using Buffer = std::vector<byte>;
                using Token32 = Token32;
                using Token64 = Token64;
                #pragma pack(pop)
                using Field = std::variant<Byte, Word, Dword, Qword, Float, Float2, Float3, Float4, Point, GUID, SocketAddress, String, CString, Optional, Array, Buffer, Token32, Token64>;

                byte const* Raw;
                PackType const& Type;
                PackTypes const& RefTypes;
                std::vector<Field> Fields;

                static Object Parse(byte const*& p, PackType const& type, PackTypes const& refTypes)
                {
                    Object object
                    {
                        .Raw = p,
                        .Type = type,
                        .RefTypes = refTypes,
                    };
                    object.Fields.resize(object.Type.Count);
                    for (auto&& [field, value] : std::views::zip(object.Type, object.Fields))
                    {
                        switch (field.Type)
                        {
                            using enum FieldType;
                            case End:               return object;
                            case MsgID:             value = Consume<Object::Word           >(p); break;
                            case Byte:              value = Consume<Object::Byte           >(p); break;
                            case Word:              value = Consume<Object::Word           >(p); break;
                            case Dword:             value = ConsumeCompressed<Object::Dword>(p); break;
                            case Qword:             value = Consume<Object::Qword          >(p); break;
                            case Float:             value = Consume<Object::Float          >(p); break;
                            case Float2:            value = Consume<Object::Float2         >(p); break;
                            case Float3:            value = Consume<Object::Float3         >(p); break;
                            case Float4:            value = Consume<Object::Float4         >(p); break;
                            case Point:             value = Object::Point { .Position = Consume<Vector3>(p), .SectionID = ConsumeCompressed<uint32>(p) }; break;
                            case GUID:              value = Consume<Object::GUID           >(p); break;
                            case SocketAddress:     value = Consume<Object::SocketAddress  >(p); break;
                            case String:            value = Object:: String((wchar_t const*)p); p += (std::get<Object:: String>(value).size() + 1) * sizeof(wchar_t); break;
                            case CString:           value = Object::CString((char    const*)p); p += (std::get<Object::CString>(value).size() + 1) * sizeof(char   ); break;
                            case Optional:          if (Consume<byte>(p)) value = std::make_unique<Object>(Parse(p, field.GetRefType(refTypes), refTypes)); else value.emplace<std::unique_ptr<Object>>(); break;
                            case ArrayFixed:        value = Array (std::from_range, std::views::repeat(0, field.Param[0]    ) | std::views::transform([&](auto) { return Parse(p, field.GetRefType(refTypes), refTypes); })); break;
                            case ArrayVarSmall:     value = Array (std::from_range, std::views::repeat(0, Consume<byte>  (p)) | std::views::transform([&](auto) { return Parse(p, field.GetRefType(refTypes), refTypes); })); break;
                            case ArrayVarLarge:     value = Array (std::from_range, std::views::repeat(0, Consume<uint16>(p)) | std::views::transform([&](auto) { return Parse(p, field.GetRefType(refTypes), refTypes); })); break;
                            case BufferFixed:       value = Buffer(std::from_range, std::span(p, field.Param[0]    )); p += std::get<Buffer>(value).size(); break;
                            case BufferVarSmall:    value = Buffer(std::from_range, std::span(p, Consume<byte>  (p))); p += std::get<Buffer>(value).size(); break;
                            case BufferVarLarge:    value = Buffer(std::from_range, std::span(p, Consume<uint16>(p))); p += std::get<Buffer>(value).size(); break;
                            case SrvAlign:          std::terminate();
                            case DwordUncompressed: value = Consume<Object::Dword>(p); break;
                            case SrvEnd:            return object;
                            case Token32:           value = Consume<Object::Token32>(p); break;
                            case Token64:           value = Consume<Object::Token64>(p); break;
                            default:                std::terminate();
                        }
                    }
                    std::terminate();
                }
                std::string FormatField(MsgLog::Parsed const& log, Parsed const& msg, Field const& value, PackField const* parentField = nullptr) const
                {
                    return std::visit(Utils::Visitor::Overloaded
                    {
                        [](Float2 value) { return std::format("<c=#FCC>{}</c> <c=#CFC>{}</c>", value.x, value.y); },
                        [](Float3 value) { return std::format("<c=#FCC>{}</c> <c=#CFC>{}</c> <c=#CCF>{}</c>", value.x, value.y, value.z); },
                        [](Float4 value) { return std::format("<c=#FCC>{}</c> <c=#CFC>{}</c> <c=#CCF>{}</c> <c=#FCF>{}</c>", value.x, value.y, value.z, value.w); },
                        [](Point value) { return std::format("<c=#FCC>{}</c> <c=#CFC>{}</c> <c=#CCF>{}</c> @ {}", value.Position.x, value.Position.y, value.Position.z, value.SectionID); },
                        [](SocketAddress value) { return std::format("{{ Family={}, FlowInfo={}, Address={::02X}, ScopeID={} }}", value.Family, value.FlowInfo, value.Address, value.ScopeID); },
                        [](String value) { return Utils::Encoding::ToUTF8(value); },
                        [](CString value) { return std::string(value); },
                        [&](Optional const& value) { return value ? std::format("{{{}}}", DisplayFormat(log, msg, *value, parentField)) : "{}"; },
                        [&](Array const& value) { return std::format("{}", value | std::views::transform([&](Object const& object) { return DisplayFormat(log, msg, object, parentField); })); },
                        [](Buffer const& value) { return std::format("{:s}", value | std::views::transform([](byte b) { return std::format("{:02X}", b); }) | std::views::join_with(" "sv)); },
                        [](Token32 value) { return std::string(value.GetString().data()); },
                        [](Token64 value) { return std::string(value.GetString().data()); },
                        [](auto const& value) { return std::format("{}", value); }
                    }, value);
                }
                auto GetChildren(Field const& value) const
                {
                    using Container = std::span<Object const>;
                    using Result = std::optional<std::span<Object const>>;
                    return std::visit(Utils::Visitor::Overloaded
                    {
                        [](Optional const& value) -> Result { return Container { value.get(), value ? 1uz : 0uz }; },
                        [](Array const& value) -> Result { return value; },
                        [](auto const& value) -> Result { return { }; },
                    }, value);
                }
            };

            uint32 Size;
            Type Type;
            Protocol Protocol;
            std::variant<Recv, Send, RecvSTS, SendSTS, TimeSync> Header;
            std::span<byte const> Data;
            std::optional<Object> Object;

            MsgID GetMsgID() const
            {
                switch (Type)
                {
                    using enum Type;
                    case Recv:
                    case Send:
                    case RecvSTS:
                    case SendSTS:
                        if (Data.size_bytes() < sizeof(MsgID))
                            std::terminate();
                        return Read<MsgID>(Data.data());
                    case TimeSync:
                        return 0;
                    default:
                        std::terminate();
                }
            }
            MsgID GetID(MsgLog::Parsed const& log) const
            {
                switch (Type)
                {
                    using enum Type;
                    case Recv:
                    case Send:
                        return GetMsgID();
                    case RecvSTS:
                    case SendSTS:
                        return log.CovertMsgSTSID(std::visit(Utils::Visitor::Overloaded
                        {
                            [](struct RecvSTS const& header) { return header.MsgSTSID; },
                            [](struct SendSTS const& header) { return header.MsgSTSID; },
                            [](auto const&) { return MsgSTSID(); },
                        }, Header));
                    case TimeSync:
                        return 0;
                    default:
                        std::terminate();
                }
            }
            ChannelID GetChannel(MsgLog::Parsed const& log) const
            {
                return std::visit(Utils::Visitor::Overloaded
                {
                    [this, &log](Recv const& header) { return header.GetTarget(log, *this).Channel; },
                    [this, &log](Send const& header) { return header.GetTarget(log, *this).Channel; },
                    [](auto const&) { return ChannelID(); },
                }, Header);
            }
        };
        struct TypeProtocol
        {
            Type Type         : 4;
            Protocol Protocol : 4;
        };

        byte const Raw[];

        uint32 GetSize() const { return ReadCompressed<uint32>(Raw); }
        Type GetType() const
        {
            byte const* p = Raw;
            ConsumeCompressed<uint32>(p);
            return Read<TypeProtocol>(p).Type;
        }
        Time::Duration GetTimeOffset(MsgLog::Parsed const& log) const
        {
            return std::visit(Utils::Visitor::Overloaded
            {
                [](Parsed::TimeSync const& timeSync) { return Time::Duration(); },
                [](auto const& header) { return header.TimeOffset; },
            }, Parse(log, false).Header);
        }
        Msg const* GetNext() const
        {
            byte const* p = Raw;
            p += ConsumeCompressed<uint32>(p);
            return (Msg const*)p;
        }
        Parsed Parse(MsgLog::Parsed const& log, bool data = true) const
        {
            byte const* p = Raw;
            auto const size = ConsumeCompressed<uint32>(p);
            auto const dataStart = p;
            Parsed msg
            {
                .Size = (uint32)size,
                .Type = Read<TypeProtocol>(p).Type,
                .Protocol = Consume<TypeProtocol>(p).Protocol,
            };
            switch (msg.Type)
            {
                using enum Type;
                case Recv:
                case Send:
                {
                    auto& header = msg.Type == Recv
                        ? (Parsed::Msg&)msg.Header.emplace<Parsed::Recv>()
                        : (Parsed::Msg&)msg.Header.emplace<Parsed::Send>();
                    header.TimeOffset = Time::Us(ConsumeCompressed<uint64>(p));
                    break;
                }
                case RecvSTS:
                case SendSTS:
                {
                    auto& header = msg.Type == RecvSTS
                        ? (Parsed::MsgSTS&)msg.Header.emplace<Parsed::RecvSTS>()
                        : (Parsed::MsgSTS&)msg.Header.emplace<Parsed::SendSTS>();
                    header.TimeOffset = Time::Us(ConsumeCompressed<uint64>(p));
                    if (log.FileHeader->Version >= 2)
                        header.MsgSTSID = Consume<uint32>(p);
                    if (auto const defSize = Consume<uint32>(p))
                    {
                        header.Type = &Read<PackType>(p);
                        p += header.Type->GetByteSize();
                        header.RefTypes = &Read<PackTypes>(p);
                        p += header.RefTypes->GetByteSize();
                    }
                    break;
                }
                case TimeSync:
                {
                    auto const& timeSync = Consume<struct TimeSync>(p);
                    msg.Header = Parsed::TimeSync { .Timestamp = Time::FromTimestampUs(timeSync.Timestamp), .TimeZoneOffset = Time::Secs(timeSync.TimeZoneOffset) };
                    break;
                }
            }
            msg.Data = { p, dataStart + msg.Size };
            if (data)
            {
                std::visit(Utils::Visitor::Overloaded
                {
                    [](Parsed::TimeSync const& timeSync) { },
                    [&log, &msg, &p](auto const& header) { msg.Object.emplace(Parsed::Object::Parse(p, header.GetType(log, msg), header.GetRefTypes(log, msg))); },
                }, msg.Header);
                if (p != msg.Data.data() + msg.Data.size_bytes())
                    std::terminate();
            }
            return msg;
        }
    };

    struct FileHeader
    {
        uint32 MSGL = std::byteswap('MSGL');
        uint32 Version;
    };
    struct LogHeader
    {
        uint32 HEAD = std::byteswap('HEAD');
        uint32 GameBuild = G::Game.Build;
        uint32 ExternalSession;
        TimeSync TimeSync;
        wchar_t AccountName[72];
    };
    struct LogPack
    {
        uint32 PACK = std::byteswap('PACK');
    };
    struct LogMsgs
    {
        uint32 MSGS = std::byteswap('MSGS');

        auto GetFirst() const { return (Msg const*)&this[1]; }
    };

    inline static struct Config : User::ConfigBase<Config>
    {
        Config() : ConfigBase("MsgLog Config", R"(User\Config\MsgLog.json)") { }

        struct Channel
        {
            std::string Name;
            std::string Notes;

            NLOHMANN_DEFINE_TYPE_ORDERED_INTRUSIVE_WITH_DEFAULT_OMITTED(Channel
                , Name
                , Notes
            )

            bool operator==(Channel const&) const = default;
        };
        struct Type
        {
            std::string Name;
            std::string DisplayFormat;
            std::string Notes;
            std::map<uint32, std::string> Fields;

            NLOHMANN_DEFINE_TYPE_ORDERED_INTRUSIVE_WITH_DEFAULT_OMITTED(Type
                , Name
                , DisplayFormat
                , Notes
                , Fields
            )

            bool operator==(Type const&) const = default;
        };
        struct Msg : Type
        {
            std::map<TypeID, Type> RefTypes;

            NLOHMANN_DEFINE_TYPE_ORDERED_INTRUSIVE_WITH_DEFAULT_OMITTED(Msg
                , Name
                , DisplayFormat
                , Notes
                , Fields
                , RefTypes
            )

            bool operator==(Msg const&) const = default;
        };
        struct Mapping
        {
            using ChannelMapping = std::map<ChannelID, GenID>;
            using TypeMapping = std::map<TypeID, GenID>;
            using MsgMapping = std::map<MsgID, GenID>;
            struct MsgProtocol
            {
                MsgMapping Send;
                MsgMapping Recv;

                NLOHMANN_DEFINE_TYPE_ORDERED_INTRUSIVE_WITH_DEFAULT(MsgProtocol
                    , Send
                    , Recv
                )

                bool operator==(MsgProtocol const&) const = default;
            };

            ChannelMapping Channels;
            TypeMapping RefTypes;
            std::map<Protocol, MsgProtocol> Protocols;
            MsgMapping STS;

            NLOHMANN_DEFINE_TYPE_ORDERED_INTRUSIVE_WITH_DEFAULT(Mapping
                , Channels
                , RefTypes
                , Protocols
                , STS
            )

            bool operator==(Mapping const&) const = default;
        };

        std::map<GenID, Channel> Channels;
        std::map<GenID, Type> RefTypes;
        std::map<GenID, Msg> Msgs;
        std::map<GameBuild, Mapping> Mappings;

        NLOHMANN_DEFINE_TYPE_ORDERED_INTRUSIVE_WITH_DEFAULT(Config
            , Channels
            , RefTypes
            , Msgs
            , Mappings
        )

        Channel& GetChannel(Parsed const& log, MsgLog::Msg::Parsed const& msg) { return GetChannel(msg.GetChannel(log), log.Header->GameBuild); }
        Channel& GetChannel(ChannelID channel, GameBuild build)
        {
            if (auto const genID = GetMapping(build).Channels[channel])
                return Channels.at(genID);
            auto const itr = Channels.try_emplace(Channels.empty() ? 1 : Channels.rbegin()->first + 1).first;
            GetMapping(build).Channels[channel] = itr->first;
            return itr->second;
        }

        Type& GetRefType(Parsed const& log, MsgLog::Msg::Parsed const& msg, PackField const& field) { return GetRefType(log, msg, field.RefTypeIndex); }
        Type& GetRefType(Parsed const& log, MsgLog::Msg::Parsed const& msg, TypeID refTypeIndex) { return GetRefType(log, msg.Type, msg.Protocol, msg.GetID(log), refTypeIndex); }
        Type& GetRefType(Parsed const& log, MsgLog::Msg::Type type, Protocol protocol, MsgID msgId, PackField const& field) { return GetRefType(log, type, protocol, msgId, field.RefTypeIndex); }
        Type& GetRefType(Parsed const& log, MsgLog::Msg::Type type, Protocol protocol, MsgID msgId, TypeID refTypeIndex)
        {
            switch (type)
            {
                using enum MsgLog::Msg::Type;
                case RecvSTS:
                case SendSTS:
                    if (log.FileHeader->Version < 4)
                        return GetMsg(type, protocol, msgId, log.Header->GameBuild).RefTypes[refTypeIndex];
                    break;
            }

            if (auto const genID = GetMapping(log.Header->GameBuild).RefTypes[refTypeIndex])
                return RefTypes.at(genID);
            auto const itr = RefTypes.try_emplace(RefTypes.empty() ? 1 : RefTypes.rbegin()->first + 1).first;
            GetMapping(log.Header->GameBuild).RefTypes[refTypeIndex] = itr->first;
            return itr->second;
        }

        Msg& GetMsg(Parsed const& log, MsgLog::Msg::Parsed const& msg) { return GetMsg(msg.Type, msg.Protocol, msg.GetID(log), log.Header->GameBuild); }
        Msg& GetMsg(MsgLog::Msg::Type type, Protocol protocol, MsgID msgId, GameBuild build)
        {
            auto& mapping = GetMapping(build);
            auto& msgMapping = [&] -> auto&
            {
                switch (type)
                {
                    using enum MsgLog::Msg::Type;
                    case Send: return mapping.Protocols[protocol].Send;
                    case Recv: return mapping.Protocols[protocol].Recv;
                    case SendSTS:
                    case RecvSTS: return mapping.STS;
                    default: std::terminate();
                }
            }();
            if (auto const genID = msgMapping[msgId])
                return Msgs.at(genID);
            auto const itr = Msgs.try_emplace(Msgs.empty() ? 1 : Msgs.rbegin()->first + 1).first;
            msgMapping[msgId] = itr->first;
            return itr->second;
        }

        bool HasMapping(GameBuild build) const { return Mappings.contains(build); }
        Mapping& CreateMapping(GameBuild build) { return Mappings[build]; }
        Mapping& GetMapping(GameBuild build)
        {
            auto itr = Mappings.upper_bound(build);
            if (itr != Mappings.begin())
                return (--itr)->second;
            return CreateMapping(build);
        }

        void BeforeSaving() override
        {
            auto cleanType = [](auto& pair)
            {
                std::erase_if(pair.second.Fields, [](auto const& pair) { return pair.second.empty(); });
            };
            std::ranges::for_each(RefTypes, cleanType);
            std::ranges::for_each(Msgs, [&](auto& pair)
            {
                cleanType(pair);
                std::ranges::for_each(pair.second.RefTypes, cleanType);
            });
            std::erase_if(Mappings, [](auto& pair) { return pair.second == Mapping(); });
        }
    } Config;

    std::string LogFilePathString;
    Msg const* SelectedMsg = nullptr;
    Msg const* TimeDiffSourceMsg = nullptr;
    bool ShowUnpackedOffsetInHex = true;
    bool GroupByChannel = true;
    bool OrderAsHandlerTable = true;

    std::string Title() override { return "MsgLog Viewer"; }
    void Draw() override
    {
        if (!G::Game.Build)
            return;

        if (auto const file = G::Services::DragDrop.AcceptFileDropOnWindow(IsLogFile))
            Load(file->string());

        if (scoped::Child("Container", { -300, -FLT_MIN }, ImGuiChildFlags_ResizeX))
        {
            if (scoped::Child("Bar", { }, ImGuiChildFlags_Borders | ImGuiChildFlags_FrameStyle | ImGuiChildFlags_AutoResizeY))
            {
                I::GetCurrentWindow()->DC.LayoutType = ImGuiLayoutType_Horizontal;
                //DrawHistoryButtons();
                I::InputTextWithHint("##File", "Log File Path", &LogFilePathString, ImGuiInputTextFlags_ElideLeft);
                if (I::Button(ICON_FA_FOLDER_OPEN " Open"))
                    Load(LogFilePathString);
            }

            if (scoped::WithStyleVar(ImGuiStyleVar_CellPadding, ImVec2(2, 0)))
            if (scoped::WithStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2()))
            if (scoped::Table("Msgs", 7, ImGuiTableFlags_NoSavedSettings | ImGuiTableFlags_ScrollY))
            {
                I::TableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed, 50);
                I::TableSetupColumn("Diff", ImGuiTableColumnFlags_WidthFixed, 100);
                I::TableSetupColumn("Time", ImGuiTableColumnFlags_WidthFixed, 110);
                I::TableSetupColumn("Type", ImGuiTableColumnFlags_WidthFixed, 80);
                I::TableSetupColumn("Channel", ImGuiTableColumnFlags_WidthFixed, 80);
                I::TableSetupColumn("ID", ImGuiTableColumnFlags_WidthFixed, 100);
                I::TableSetupColumn("Data", ImGuiTableColumnFlags_WidthStretch);
                I::TableSetupScrollFreeze(0, 1);
                I::TableHeadersRow();

                if (Parsed.FileHeader)
                {
                    std::optional<Time::Point> timeDiffSource;
                    if (auto const source = TimeDiffSourceMsg ? TimeDiffSourceMsg : SelectedMsg)
                        timeDiffSource = Parsed.GetMsgTime(source);

                    ImGuiListClipper clipper;
                    clipper.Begin(Parsed.MsgIndex.size(), I::GetTextLineHeight());
                    while (clipper.Step())
                    {
                        // Calculate timestamp before the virtualized segment that will be rendered
                        auto const firstDisplayed = Parsed.MsgIndex[clipper.DisplayStart];
                        auto time = Parsed.GetMsgTime(firstDisplayed) - firstDisplayed->GetTimeOffset(Parsed);

                        for (auto const [index, msgPtr] : std::span(Parsed.MsgIndex.data() + clipper.DisplayStart, clipper.DisplayEnd - clipper.DisplayStart) | std::views::enumerate)
                        {
                            auto const msg = msgPtr->Parse(Parsed);
                            I::TableNextRow();
                            I::TableNextColumn();
                            if (I::Selectable(std::format("{}", index + clipper.DisplayStart).c_str(), SelectedMsg == msgPtr, ImGuiSelectableFlags_AllowOverlap | ImGuiSelectableFlags_SpanAllColumns, { 0, I::GetTextLineHeight() }))
                                SelectedMsg = SelectedMsg != msgPtr ? msgPtr : nullptr;

                            std::visit(Utils::Visitor::Overloaded
                            {
                                [&msg, &time, timeDiffSource](Msg::Parsed::TimeSync const& timeSync)
                                {
                                    auto const syncDifference = timeSync.Timestamp - time;
                                    time = timeSync.Timestamp;
                                    I::TableNextColumn(); I::RightAlignedText(Utils::Format::DurationShort(timeDiffSource ? time - *timeDiffSource : Time::ToMs(syncDifference)));
                                    I::TableNextColumn(); I::TextUnformatted(std::format("{:%T}", Time::ToLocal(time)).c_str());
                                    I::TableNextColumn(); I::TextUnformatted(magic_enum::enum_name(msg.Type).data());
                                    I::TableNextColumn();
                                    I::TableNextColumn();
                                    I::TableNextColumn();
                                },
                                [this, &msg, &time, timeDiffSource](auto const& header)
                                {
                                    time += header.TimeOffset;
                                    auto const display = DisplayFormat(Parsed, msg, *msg.Object);
                                    auto const& msgName = Config.GetMsg(Parsed, msg).Name;
                                    auto const& channelName = Config.GetChannel(Parsed, msg).Name;
                                    I::TableNextColumn(); I::RightAlignedText(Utils::Format::DurationShort(timeDiffSource ? time - *timeDiffSource : Time::ToMs(header.TimeOffset)));
                                    I::TableNextColumn(); I::TextUnformatted(std::format("{:%T}", Time::ToLocal(time)).c_str());
                                    I::TableNextColumn();
                                    switch (msg.Type)
                                    {
                                        using enum Msg::Type;
                                        case Recv:    I::TextColored({ 1.0f, 0.50f, 0.0f, 1.0f }, ICON_FA_MAGNIFYING_GLASS " %s", magic_enum::enum_name(msg.Type).data()); break;
                                        case RecvSTS: I::TextColored({ 1.0f, 0.75f, 0.5f, 1.0f }, ICON_FA_MAGNIFYING_GLASS " %s", magic_enum::enum_name(msg.Type).data()); break;
                                        case Send:    I::TextColored({ 0.0f, 0.50f, 1.0f, 1.0f }, ICON_FA_PAPER_PLANE_TOP  " %s", magic_enum::enum_name(msg.Type).data()); break;
                                        case SendSTS: I::TextColored({ 0.5f, 0.75f, 1.0f, 1.0f }, ICON_FA_PAPER_PLANE_TOP  " %s", magic_enum::enum_name(msg.Type).data()); break;
                                    }
                                    I::TableNextColumn(); if (!channelName.empty()) I::TextUnformatted(channelName.c_str()); else I::Text("%u", msg.GetChannel(Parsed));
                                    I::TableNextColumn(); if (!msgName.empty()) I::TextUnformatted(msgName.c_str()); else I::Text("%u", msg.GetID(Parsed));
                                    I::TableNextColumn(); I::TextUnformatted((display.empty() ? std::format("{::02X}", msg.Data) : display).c_str());
                                },
                            }, msg.Header);
                        }
                    }
            }
            }
        }
        I::SameLine(0, 0);
        if (scoped::Child("Sidebar", { -FLT_MIN, -FLT_MIN }))
        {
            auto filterField = [](PackField const& field, uint32& unpackedSize, uint32& unpackedOffset)
            {
                unpackedOffset = unpackedSize;
                switch (field.Type)
                {
                    using enum FieldType;
                    case End:               return false;
                    case MsgID:             unpackedSize += sizeof(MsgLog::MsgID); return false;
                    case Byte:              unpackedSize += sizeof(Msg::Parsed::Object::Byte); break;
                    case Word:              unpackedSize += sizeof(Msg::Parsed::Object::Word); break;
                    case Dword:             unpackedSize += sizeof(Msg::Parsed::Object::Dword); break;
                    case Qword:             unpackedSize += sizeof(Msg::Parsed::Object::Qword); break;
                    case Float:             unpackedSize += sizeof(Msg::Parsed::Object::Float); break;
                    case Float2:            unpackedSize += sizeof(Msg::Parsed::Object::Float2); break;
                    case Float3:            unpackedSize += sizeof(Msg::Parsed::Object::Float3); break;
                    case Float4:            unpackedSize += sizeof(Msg::Parsed::Object::Float4); break;
                    case Point:             unpackedSize += sizeof(Msg::Parsed::Object::Point); break;
                    case GUID:              unpackedSize += sizeof(Msg::Parsed::Object::GUID); break;
                    case SocketAddress:     unpackedSize += sizeof(Msg::Parsed::Object::SocketAddress); break;
                    case String:            unpackedSize += sizeof(wchar_t const*); break;
                    case CString:           unpackedSize += sizeof(char const*); break;
                    case Optional:          unpackedSize += sizeof(void const*); break;
                    case ArrayFixed:        unpackedSize += sizeof(void const*); break;
                    case ArrayVarSmall:     unpackedSize += sizeof(byte) + sizeof(void const*); break;
                    case ArrayVarLarge:     unpackedSize += sizeof(uint16) + sizeof(void const*); break;
                    case BufferFixed:       unpackedSize += sizeof(byte const*);  break;
                    case BufferVarSmall:    unpackedSize += sizeof(byte) + sizeof(byte const*); break;
                    case BufferVarLarge:    unpackedSize += sizeof(uint16) + sizeof(byte const*); break;
                    case SrvAlign:          std::terminate();
                    case DwordUncompressed: unpackedSize += sizeof(Msg::Parsed::Object::Dword); break;
                    case SrvEnd:            return false;
                    case Token32:           unpackedSize += sizeof(Msg::Parsed::Object::Token32); break;
                    case Token64:           unpackedSize += sizeof(Msg::Parsed::Object::Token64); break;
                    default:                std::terminate();
                }
                return true;
            };
            auto drawField = [this](uint32 index, PackField const& field, Config::Type& configType, uint32 unpackedOffset, bool opens)
            {
                I::TableNextColumn();
                I::SetNextItemAllowOverlap();
                auto const open = I::TreeNodeEx("##Fold", ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_FramePadding | ImGuiTreeNodeFlags_SpanAllColumns | ImGuiTreeNodeFlags_DrawLinesToNodes | (!opens ? ImGuiTreeNodeFlags_Leaf : 0));
                I::SameLine(0, 0);
                I::SetNextItemWidth(-FLT_MIN);
                I::InputTextWithHint("##Name", magic_enum::enum_name(field.Type).data(), &configType.Fields[index]);

                I::TableNextColumn();
                if (scoped::WithStyleVarX(ImGuiStyleVar_SelectableTextAlign, 1.0f))
                    if (auto const text = ShowUnpackedOffsetInHex ? std::format("{:X}", unpackedOffset) : std::format("{}", unpackedOffset); I::Selectable(text.c_str()))
                        I::SetClipboardText(text.c_str());
                if (I::IsItemClicked(ImGuiMouseButton_Right))
                    ShowUnpackedOffsetInHex ^= true;
                I::SetItemTooltip("Unpacked offset: 0x%X (%u)<c=#8>\nClick to copy\nRight-click to toggle between dec and hex display</c>", unpackedOffset, unpackedOffset);

                I::TableNextColumn();
                I::Text("<c=#4>%s</c>", magic_enum::enum_name(field.Type).data());
                return open;
            };
            struct DrawFieldTypeOptions
            {
                std::optional<uint32> ChildrenCount;
                bool Name = true;
                bool DisplayFormat = true;
                bool Notes = true;
            };
            auto drawFieldType = [](Config::Type& configType, PackField const* field, DrawFieldTypeOptions const& options = { })
            {
                bool needSameLine = false;
                if (options.ChildrenCount || field && field->Param[0])
                {
                    I::InputTextReadOnly("##ChildrenCount", options.ChildrenCount ? std::to_string(*options.ChildrenCount) : std::to_string(field->Param[0]));
                    I::SameLine(0, 0);
                    I::TextUnformatted("<c=#4>x</c>");
                    needSameLine = true;
                }
                if (options.Name)
                {
                    if (needSameLine)
                        I::SameLine(0, 0);

                    I::SetNextItemWidth(I::GetContentRegionAvail().x / 3);
                    I::InputTextWithHint("##RefTypeName", "Type Name", &configType.Name);
                    needSameLine = true;
                }
                if (options.DisplayFormat)
                {
                    if (needSameLine)
                        I::SameLine(0, 0);

                    I::SetNextItemWidth(I::GetContentRegionAvail().x / 2);
                    I::InputTextWithHint("##RefTypeDisplayFormat", ICON_FA_EYE " Display Format", &configType.DisplayFormat);
                    needSameLine = true;
                }
                if (options.DisplayFormat)
                {
                    if (needSameLine)
                        I::SameLine(0, 0);

                    I::SetNextItemWidth(-FLT_MIN);
                    I::InputTextWithHint("##RefTypeNotes", ICON_FA_PEN_TO_SQUARE " Notes", &configType.Notes);
                    needSameLine = true;
                }
            };

            if (SelectedMsg)
            {
                auto const msg = SelectedMsg->Parse(Parsed);
                switch (msg.Type)
                {
                    using enum Msg::Type;
                    case Recv:
                    case Send:
                    case RecvSTS:
                    case SendSTS:
                    {
                        auto& configChannel = Config.GetChannel(Parsed, msg);
                        auto& configMsg = Config.GetMsg(Parsed, msg);
                        I::SetNextItemWidth(60);
                        I::InputTextWithHint("##ChannelName", "Channel", &configChannel.Name);
                        I::SameLine();
                        I::SetNextItemWidth(-FLT_MIN);
                        I::InputTextWithHint("##Name", "Msg Name", &configMsg.Name);
                        I::SetNextItemWidth(-FLT_MIN);
                        I::InputTextWithHint("##DisplayFormat", ICON_FA_EYE " Display Format", &configMsg.DisplayFormat);
                        I::InputTextEx("##Notes", ICON_FA_PEN_TO_SQUARE " Notes", &configMsg.Notes, { -FLT_MIN, 80 }, ImGuiInputTextFlags_Multiline);

                        if (scoped::WithStyleVar(ImGuiStyleVar_CellPadding, ImVec2(2, 0)))
                        if (scoped::WithStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2()))
                        if (scoped::Table("Fields", 4, ImGuiTableFlags_NoSavedSettings | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable, { -FLT_MIN, -FLT_MIN }))
                        {
                            I::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 1);
                            I::TableSetupColumn("@", ImGuiTableColumnFlags_WidthFixed, 30);
                            I::TableSetupColumn("Type", ImGuiTableColumnFlags_WidthFixed, 50);
                            I::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 2);
                            I::TableSetupScrollFreeze(0, 1);
                            I::TableHeadersRow();

                            [this, &msg, filterField, drawField, drawFieldType](this auto&& recurse, struct Msg::Parsed::Object const& object, Config::Type& configType, PackField const* parentField = nullptr) -> void
                            {
                                scoped::WithID(object.Raw);
                                uint32 unpackedSize = 0;
                                for (auto const& [index, field, value] : std::views::zip(std::views::iota(0), object.Type, object.Fields))
                                {
                                    uint32 unpackedOffset;
                                    if (!filterField(field, unpackedSize, unpackedOffset))
                                        continue;

                                    auto const children = object.GetChildren(value);

                                    scoped::WithID(&field);
                                    I::TableNextRow();
                                    auto const open = drawField(index, field, configType, unpackedOffset, children && !children->empty());

                                    I::TableNextColumn();
                                    if (children)
                                    {
                                        auto const& refType = field.GetRefType(object.RefTypes);
                                        auto& configRefType = Config.GetRefType(Parsed, msg, field);
                                        drawFieldType(configRefType, &field, { .ChildrenCount = children->size() });

                                        if (open)
                                        {
                                            for (auto const& [index, child] : *children | std::views::enumerate)
                                            {
                                                if (field.Type == FieldType::Optional)
                                                    recurse(child, configRefType, &field);
                                                else
                                                {
                                                    I::TableNextRow();
                                                    I::TableNextColumn();
                                                    I::SetNextItemAllowOverlap();
                                                    auto const open = I::TreeNodeEx(child.Raw, ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_FramePadding | ImGuiTreeNodeFlags_SpanAllColumns | ImGuiTreeNodeFlags_DrawLinesToNodes, "[%u]", (uint32)index);

                                                    I::TableNextColumn();

                                                    I::TableNextColumn();
                                                    I::Text("<c=#8>%s</c>", (!configRefType.Name.empty() ? configRefType.Name : std::format("RefType #{}", field.RefTypeIndex)).c_str());

                                                    I::TableNextColumn();
                                                    I::SetNextItemWidth(-FLT_MIN);
                                                    if (scoped::WithColorVar(ImGuiCol_Text, I::GetColorU32(ImGuiCol_Text, 0.5f)))
                                                        I::InputTextReadOnly("##Value", DisplayFormat(Parsed, msg, child, &field));

                                                    if (open)
                                                    {
                                                        recurse(child, configRefType, &field);
                                                        I::TreePop();
                                                    }
                                                }
                                            }
                                        }
                                    }
                                    else
                                    {
                                        I::SetNextItemWidth(-FLT_MIN);
                                        I::InputTextReadOnly("##Value", object.FormatField(Parsed, msg, value, parentField));
                                    }
                                    if (open)
                                        I::TreePop();
                                }
                            }(*msg.Object, configMsg);
                        }
                        break;
                    }
                    case TimeSync:
                        break;
                    default:
                        std::terminate();
                }
            }
            else
            {
                I::Checkbox("Group by Channel", &GroupByChannel);
                I::SameLine();
                if (scoped::Disabled(!GroupByChannel || Parsed.FileHeader && Parsed.FileHeader->Version < 4))
                    I::Checkbox("Order as in Handler Table", &OrderAsHandlerTable);

                if (scoped::WithStyleVar(ImGuiStyleVar_CellPadding, ImVec2(2, 0)))
                if (scoped::WithStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2()))
                if (scoped::Table("Msgs", 3, ImGuiTableFlags_NoSavedSettings | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable, { -FLT_MIN, -FLT_MIN }))
                {
                    I::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthStretch, 1);
                    I::TableSetupColumn("@", ImGuiTableColumnFlags_WidthFixed, 50);
                    I::TableSetupColumn("Type", ImGuiTableColumnFlags_WidthFixed, 100);
                    I::TableSetupScrollFreeze(0, 1);
                    I::TableHeadersRow();

                    auto drawTarget = [this, filterField, drawField, drawFieldType](Msg::Type msgType, Protocol protocol, MsgID msgId, ChannelID channel, PackType const& type, PackTypes const& refTypes)
                    {
                        auto& configMsg = Config.GetMsg(msgType, protocol, msgId, Parsed.Header->GameBuild);

                        scoped::WithID(msgId);
                        I::TableNextRow();

                        I::TableNextColumn();
                        I::SetNextItemAllowOverlap();
                        auto const open = I::TreeNodeEx("##Fold", ImGuiTreeNodeFlags_FramePadding | ImGuiTreeNodeFlags_SpanAllColumns | ImGuiTreeNodeFlags_DrawLinesToNodes, "");
                        I::SameLine(0, 0);
                        switch (msgType)
                        {
                            using enum Msg::Type;
                            case Recv:    I::TextColored({ 1.0f, 0.50f, 0.0f, 1.0f }, ICON_FA_MAGNIFYING_GLASS); break;
                            case RecvSTS: I::TextColored({ 1.0f, 0.75f, 0.5f, 1.0f }, ICON_FA_MAGNIFYING_GLASS); break;
                            case Send:    I::TextColored({ 0.0f, 0.50f, 1.0f, 1.0f }, ICON_FA_PAPER_PLANE_TOP ); break;
                            case SendSTS: I::TextColored({ 0.5f, 0.75f, 1.0f, 1.0f }, ICON_FA_PAPER_PLANE_TOP ); break;
                        }
                        I::SameLine();
                        I::SetNextItemWidth(-FLT_MIN);
                        I::InputTextWithHint("##MsgName", std::format("Msg #{}", msgId).c_str(), &configMsg.Name);

                        I::TableNextColumn();
                        I::RightAlignedText("<c=#8>{}</c>", msgId);

                        I::TableNextColumn();
                        I::Text("<c=#4>%s</c>", Config.GetChannel(channel, Parsed.Header->GameBuild).Name.c_str());

                        if (open)
                        {
                            I::TableNextRow();
                            I::TableNextColumn();
                            drawFieldType(configMsg, nullptr, { .Name = false });

                            [this, filterField, drawField, drawFieldType, msgType, protocol, msgId](this auto&& recurse, PackType const& type, PackTypes const& refTypes, Config::Type& configType, PackField const* parentField = nullptr) -> void
                            {
                                uint32 unpackedSize = 0;
                                for (auto const& [index, field] : std::views::zip(std::views::iota(0), type))
                                {
                                    uint32 unpackedOffset;
                                    if (!filterField(field, unpackedSize, unpackedOffset))
                                        continue;

                                    scoped::WithID(&field);
                                    I::TableNextRow();
                                    auto const open = drawField(index, field, configType, unpackedOffset, field.RefTypeIndex);

                                    if (field.RefTypeIndex && open)
                                    {
                                        I::TableNextRow();
                                        I::TableNextColumn();
                                        auto const& refType = field.GetRefType(refTypes);
                                        auto& configRefType = Config.GetRefType(Parsed, msgType, protocol, msgId, field);
                                        drawFieldType(configRefType, &field);

                                        recurse(refType, refTypes, configRefType, &field);
                                    }
                                    if (open)
                                        I::TreePop();
                                }
                            }(type, refTypes, configMsg);
                            I::TreePop();
                        }
                    };

                    if (Parsed.FileHeader)
                    {
                        for (auto const& protocol : *Parsed.Protocols)
                        {
                            I::TableNextRow();

                            I::TableNextColumn();
                            I::SetNextItemAllowOverlap();
                            auto const open = I::TreeNodeEx(&protocol, ImGuiTreeNodeFlags_FramePadding | ImGuiTreeNodeFlags_SpanAllColumns | ImGuiTreeNodeFlags_DrawLinesToNodes, "%s", magic_enum::enum_name(protocol.Protocol).data());

                            I::TableNextColumn();
                            I::RightAlignedText("<c=#4>{}</c>", std::to_underlying(protocol.Protocol));

                            I::TableNextColumn();
                            I::TextUnformatted("<c=#2>Protocol</c>");

                            if (open)
                            {
                                std::vector<std::tuple<Msg::Type, MsgID, PackTarget const*>> targets;
                                targets.reserve(protocol.SendTargetsCount + protocol.RecvTargetsCount);
                                auto drawTargets = [this, drawTarget, protocol = protocol.Protocol](std::ranges::range auto const& targets)
                                {
                                    for (auto const& [type, msgId, target] : targets)
                                    {
                                        if (!target)
                                        {
                                            I::TableNextRow();
                                            I::TableNextColumn();
                                            I::Dummy({ 5, 5 });
                                            continue;
                                        }

                                        if (scoped::WithID(std::to_underlying(type)))
                                            drawTarget(type, protocol, msgId, target->Channel, target->Type, *Parsed.RefTypes);
                                    }
                                };

                                if (GroupByChannel)
                                {
                                    ChannelID const maxChannel = std::ranges::max(protocol.GetTargets(), { }, &PackTarget::Channel).Channel;
                                    for (ChannelID channel = 0; channel <= maxChannel; ++channel)
                                    {
                                        if (!std::ranges::contains(protocol.GetTargets() | std::views::filter([](PackTarget const& target) { return target.Type.Count; }), channel, &PackTarget::Channel))
                                            continue;

                                        scoped::WithID(channel);
                                        I::TableNextRow();

                                        I::TableNextColumn();
                                        I::SetNextItemAllowOverlap();
                                        auto const open = I::TreeNodeEx("##Fold", ImGuiTreeNodeFlags_FramePadding | ImGuiTreeNodeFlags_SpanAllColumns | ImGuiTreeNodeFlags_DrawLinesToNodes, "");
                                        I::SameLine(0, 0);
                                        I::SetNextItemWidth(-FLT_MIN);
                                        I::InputTextWithHint("##ChannelName", std::format("Channel #{}", channel).c_str(), &Config.GetChannel(channel, Parsed.Header->GameBuild).Name);

                                        I::TableNextColumn();
                                        I::RightAlignedText("<c=#4>{}</c>", channel);

                                        I::TableNextColumn();
                                        I::TextUnformatted("<c=#2>Channel</c>");

                                        if (open)
                                        {
                                            using Map = std::map<MsgID, PackTarget const*>;
                                            auto pipeline = std::views::transform(proj::addressof)
                                                | std::views::enumerate
                                                | std::views::filter([channel](auto const& tuple) { return std::get<1>(tuple)->Type.Count && std::get<1>(tuple)->Channel == channel; });
                                            Map sendTargets { std::from_range, protocol.GetSendTargets() | pipeline };
                                            Map recvTargets { std::from_range, protocol.GetRecvTargets() | pipeline };
                                            if (GroupByChannel && OrderAsHandlerTable && Parsed.FileHeader->Version >= 4)
                                            {
                                                auto const& protocolChannels = Parsed.GetProtocolChannels(protocol.Protocol);
                                                for (auto const& channels : protocolChannels.Channels)
                                                {
                                                    if (channels.Channel != channel)
                                                        continue;

                                                    for (auto first = true; auto const& msgs : channels.Msgs)
                                                    {
                                                        if (!first)
                                                            targets.emplace_back(Msg::Type::Send, 0, nullptr);

                                                        for (auto const msg : msgs.GetSendMsgs())
                                                        {
                                                            targets.emplace_back(std::tuple_cat(std::make_tuple(Msg::Type::Send), *sendTargets.find(msg)));
                                                            sendTargets.erase(msg);
                                                        }
                                                        for (auto const msg : msgs.GetRecvMsgs())
                                                        {
                                                            targets.emplace_back(std::tuple_cat(std::make_tuple(Msg::Type::Recv), *recvTargets.find(msg)));
                                                            recvTargets.erase(msg);
                                                        }

                                                        first = false;
                                                    }
                                                }

                                                if (!sendTargets.empty() || !recvTargets.empty())
                                                    targets.emplace_back(Msg::Type::Send, 0, nullptr);
                                            }
                                            auto transform = [](Msg::Type type) { return std::views::transform([type](auto const& pair) { return std::tuple_cat(std::make_tuple(type), pair); }); };
                                            targets.append_range(sendTargets | transform(Msg::Type::Send));
                                            targets.append_range(recvTargets | transform(Msg::Type::Recv));
                                            drawTargets(targets);
                                            I::TreePop();
                                        }
                                    }
                                }
                                else
                                {
                                    auto pipeline = [](Msg::Type type)
                                    {
                                        return std::views::transform(proj::addressof)
                                            | std::views::enumerate
                                            | std::views::filter([](auto const& tuple) { return std::get<1>(tuple)->Type.Count; })
                                            | std::views::transform([type](auto const& tuple) { return std::tuple_cat(std::make_tuple(type), tuple); });
                                    };
                                    targets.append_range(protocol.GetSendTargets() | pipeline(Msg::Type::Send));
                                    targets.append_range(protocol.GetRecvTargets() | pipeline(Msg::Type::Recv));
                                    drawTargets(targets);
                                }

                                I::TreePop();
                            }
                        }

                        {
                            I::TableNextRow();

                            I::TableNextColumn();
                            I::SetNextItemAllowOverlap();
                            auto const open = I::TreeNodeEx("STS", ImGuiTreeNodeFlags_FramePadding | ImGuiTreeNodeFlags_SpanAllColumns | ImGuiTreeNodeFlags_DrawLinesToNodes);

                            I::TableNextColumn();

                            I::TableNextColumn();
                            I::TextUnformatted("<c=#2>Synthetic</c>");

                            if (open)
                            {
                                for (auto const& [msgSTSId, stsDef] : Parsed.STSLUT)
                                    drawTarget(Msg::Type::RecvSTS, (Protocol)999, Parsed.CovertMsgSTSID(msgSTSId), 0, *stsDef.Type, *stsDef.RefTypes);
                                I::TreePop();
                            }
                        }
                    }
                }
            }
        }
    }

private:
    std::vector<byte> FileData;
    struct Parsed
    {
        struct STS
        {
            PackType const* Type;
            PackTypes const* RefTypes;
            PackSTS const* PackSTS = nullptr;
        };

        FileHeader const* FileHeader = nullptr;
        LogHeader const* Header = nullptr;
        LogPack const* Pack = nullptr;
        Time::Point StartTimestamp;
        Time::Secs StartTimeZoneOffset;
        std::wstring_view AccountName;
        PackProtocols const* Protocols = nullptr;
        std::vector<PackProtocol const*> ProtocolsLUT;
        PackProtocolChannels const* ProtocolChannels = nullptr;
        std::vector<PackProtocolChannel const*> ProtocolChannelsLUT;
        PackSTSs const* STSs = nullptr;
        std::map<MsgSTSID, STS> STSLUT;
        PackTypes const* RefTypes = nullptr;
        LogMsgs const* Msgs = nullptr;
        std::vector<Msg const*> MsgIndex;
        std::map<Msg const*, Time::Point> TimeIndex;
        // TODO: Fast LUT for everything

        PackProtocol const& GetProtocol(Protocol protocol) const { return *ProtocolsLUT[std::to_underlying(protocol)]; }
        PackProtocolChannel const& GetProtocolChannels(Protocol protocol) const { return *ProtocolChannelsLUT[std::to_underlying(protocol)]; }
        STS const& GetSTS(MsgSTSID id) const { return STSLUT.at(id); }
        Time::Point GetMsgTime(Msg const* msg) const
        {
            decltype(MsgIndex)::const_iterator catchupStart;
            Time::Point time;
            if (auto itr = TimeIndex.upper_bound(msg); itr != TimeIndex.begin())
            {
                --itr;
                catchupStart = std::ranges::find(MsgIndex, itr->first);
                time = itr->second;
            }
            else
            {
                catchupStart = MsgIndex.begin();
                time = StartTimestamp;
            }

            for (auto const msgPtr : std::span(&*catchupStart, &*std::ranges::find(catchupStart, MsgIndex.end(), msg) + 1))
                time += msgPtr->GetTimeOffset(*this);

            return time;
        }
        MsgID CovertMsgSTSID(MsgSTSID id) const
        {
            if (!id)
                return id;
            if (FileHeader->Version >= 3)
                return id;
            if (FileHeader->Version >= 2)
                return 1 + std::distance(STSLUT.begin(), STSLUT.find(id));
            std::terminate();
        }

        bool Parse(std::span<byte const> fileData)
        {
            *this = { };
            byte const* p = fileData.data();
            FileHeader = &Consume<MsgLog::FileHeader>(p);
            if (FileHeader->MSGL != std::byteswap('MSGL'))
                return false;
            switch (FileHeader->Version)
            {
                case 1:
                case 2:
                case 3:
                case 4:
                {
                    Header = &Consume<LogHeader>(p);
                    if (Header->HEAD != std::byteswap('HEAD'))
                        return false;

                    StartTimestamp = Time::FromTimestampUs(Header->TimeSync.Timestamp);
                    StartTimeZoneOffset = Time::Secs(Header->TimeSync.TimeZoneOffset);
                    AccountName = Header->AccountName;

                    Pack = &Consume<LogPack>(p);
                    if (Pack->PACK != std::byteswap('PACK'))
                        return false;

                    Protocols = &Consume<PackProtocols>(p);
                    p += Protocols->GetElementsByteSize();
                    for (auto const& protocol : *Protocols)
                    {
                        ProtocolsLUT.resize(std::to_underlying(protocol.Protocol) + 1);
                        ProtocolsLUT[std::to_underlying(protocol.Protocol)] = &protocol;
                    }

                    if (FileHeader->Version >= 4)
                    {
                        ProtocolChannels = &Consume<PackProtocolChannels>(p);
                        p += ProtocolChannels->GetElementsByteSize();
                        for (auto const& protocolChannel : *ProtocolChannels)
                        {
                            ProtocolChannelsLUT.resize(std::to_underlying(protocolChannel.Protocol) + 1);
                            ProtocolChannelsLUT[std::to_underlying(protocolChannel.Protocol)] = &protocolChannel;
                        }

                        STSs = &Consume<PackSTSs>(p);
                        p += STSs->GetElementsByteSize();
                    }

                    RefTypes = &Consume<PackTypes>(p);
                    p += RefTypes->GetElementsByteSize();

                    if (STSs)
                        for (auto const& [index, sts] : *STSs | std::views::enumerate)
                            STSLUT.try_emplace(1 + index, &sts.Type, RefTypes, &sts);

                    Msgs = &Consume<LogMsgs>(p);
                    if (Msgs->MSGS != std::byteswap('MSGS'))
                        return false;

                    auto msg = Msgs->GetFirst();
                    while ((byte const*)msg < fileData.data() + fileData.size_bytes())
                    {
                        auto const next = msg->GetNext();
                        if ((byte const*)next > fileData.data() + fileData.size_bytes())
                            return false; // Fail if this packet won't be fully read

                        MsgIndex.emplace_back(msg);
                        if (!(MsgIndex.size() % 1000))
                            OutputDebugStringA(std::format("Loading {} / {} ({}%)", (byte const*)msg - fileData.data(), fileData.size(), 100.0f * ((byte const*)msg - fileData.data()) / fileData.size()).c_str());
                        switch (auto const type = msg->GetType())
                        {
                            using enum Msg::Type;
                            case RecvSTS:
                            case SendSTS:
                            {
                                if (FileHeader->Version < 4)
                                {
                                    auto const header = msg->Parse(*this, false).Header;
                                    auto const& sts = type == RecvSTS ? (Msg::Parsed::MsgSTS const&)std::get<Msg::Parsed::RecvSTS>(header) : std::get<Msg::Parsed::SendSTS>(header);
                                    if (sts.MsgSTSID && (sts.Type || sts.RefTypes))
                                        if (!STSLUT.try_emplace(sts.MsgSTSID, sts.Type, sts.RefTypes).second)
                                            return false;
                                }
                                break;
                            }
                            case TimeSync:
                                TimeIndex.emplace(msg, std::get<Msg::Parsed::TimeSync>(msg->Parse(*this, false).Header).Timestamp);
                                break;
                        }
                        msg = next;
                    }
                    break;
                }
            }
            return true;
        }
    } Parsed;

    bool Load(std::filesystem::path const& path)
    {
        LogFilePathString = path.string();

        FileData.resize(file_size(path));
        std::ifstream(path, std::ios::binary).read((char*)FileData.data(), FileData.size());

        SelectedMsg = nullptr;
        TimeDiffSourceMsg = nullptr;

        Parsed = { };
        return Parsed.Parse(FileData);
    }
    static bool IsLogFile(std::filesystem::path const& path)
    {
        if (file_size(path) < sizeof(FileHeader))
            return false;

        FileHeader header, expected;
        std::ifstream(path, std::ios::binary).read((char*)&header, sizeof(FileHeader::MSGL));
        return header.MSGL == expected.MSGL;
    }

    static std::string DisplayFormat(struct Parsed const& log, Msg::Parsed const& msg, struct Msg::Parsed::Object const& object, PackField const* parentField = nullptr)
    {
        Config::Type& configType = (parentField ? Config.GetRefType(log, msg, *parentField) : Config.GetMsg(log, msg));
        std::string_view const format = configType.DisplayFormat;
        std::string result;
        if (format.empty())
        {
            result.reserve(100);
            result.append("<c=#8>{");
            for (auto first = true; auto const& [index, field, value] : std::views::zip(std::views::iota(0), object.Type, object.Fields))
            {
                switch (field.Type)
                {
                    case FieldType::End:
                    case FieldType::MsgID:
                    case FieldType::SrvAlign:
                    case FieldType::SrvEnd:
                        continue;
                }

                if (!first)
                    result.append(", ");

                auto const name = configType.Fields[index];
                if (!name.empty())
                {
                    result.append(name);
                    result.push_back('=');
                }
                result.append("</c>");
                result.append(object.FormatField(log, msg, value, &field));
                result.append("<c=#8>");
                first = false;
            }
            result.append("}</c>");
        }

        result.reserve(format.size() * 2);

        size_t pos = 0;
        while (pos < format.size())
        {
            auto const brace = format.find_first_of("{}", pos);
            if (brace == std::string_view::npos)
            {
                result.append(format.substr(pos));
                break;
            }

            result.append(format.substr(pos, brace - pos));

            if (format[brace] == '}')
            {
                result.push_back('}');
                pos = brace + 1;
                if (brace + 1 < format.size() && format[brace + 1] == '}')
                    ++pos;
                continue;
            }

            if (brace + 1 < format.size() && format[brace + 1] == '{')
            {
                result.push_back('{');
                pos = brace + 2;
                continue;
            }

            auto const close = format.find('}', brace + 1);
            if (close == std::string_view::npos)
            {
                result.append(format.substr(brace));
                break;
            }

            auto const key = format.substr(brace + 1, close - brace - 1);
            if (!key.empty())
            {
                for (auto const& [index, field, value] : std::views::zip(std::views::iota(0), object.Type, object.Fields))
                {
                    if (configType.Fields[index] == key)
                    {
                        result.append(object.FormatField(log, msg, value, &field));
                        goto next;
                    }
                }
            }
            result.append(format.substr(brace, close - brace + 1));

            next:
            pos = close + 1;
        }

        return result;
    }
};

}

export namespace GW2Viewer::G::Windows { UI::Windows::MsgLog MsgLog; }
