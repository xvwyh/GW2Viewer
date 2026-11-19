export module GW2Viewer.UI.Windows.Demangle;
import GW2Viewer.Common;
import GW2Viewer.Common.Hash;
import GW2Viewer.Common.Time;
import GW2Viewer.Data.Content;
import GW2Viewer.Data.Content.Mangling;
import GW2Viewer.Data.Game;
import GW2Viewer.UI.Controls;
import GW2Viewer.UI.ImGui;
import GW2Viewer.UI.Notifications;
import GW2Viewer.UI.Windows.Window;
import GW2Viewer.User.Config;
import GW2Viewer.Utils.Async;
import GW2Viewer.Utils.Encoding;
import GW2Viewer.Utils.Sort;
import GW2Viewer.Utils.Visitor;
import std;
import <boost/algorithm/string.hpp>;
import <experimental/generator>;
#include "Macros.h"

export namespace GW2Viewer::UI::Windows
{

struct Demangle : Window
{
    Utils::Async::Scheduler Async;
    std::mutex Lock;
    std::unordered_multimap<Data::Content::ContentNamespace const*, std::wstring> NamespaceResults;
    std::unordered_multimap<Data::Content::ContentObject const*, std::wstring> ContentResults;
    std::wstring ResultsPrefix;
    bool BruteforceObjects = false;
    bool BruteforceNamespaces = true;
    bool BruteforceRecursively = false;
    bool BruteforceRecursiveActive = false;
    std::deque<Data::Content::ContentNamespace const*> BruteforceRecursiveQueue;
    std::unordered_set<Data::Content::ContentNamespace const*> BruteforceRecursiveProcessed;
    Data::Content::ContentNamespace const* BruteforceRecursiveSkipTo = nullptr;
    bool BruteforceDictionaryTryNamespaceNames = false;
    bool BruteforceDictionaryTryLowercase = false;

    using NamespaceResultType = decltype(NamespaceResults)::value_type;
    using ContentResultType = decltype(ContentResults)::value_type;
    using UnionResultType = std::variant<NamespaceResultType, ContentResultType>;
    struct ActionApply { UnionResultType const Result; std::wstring OldName; std::vector<UnionResultType> RemovedResults; };
    struct ActionRemove { UnionResultType const Result; };
    using Action = std::variant<ActionApply, ActionRemove>;
    std::stack<Action> HistoryUndo, HistoryRedo;

    std::mutex UILock;
    std::wstring BruteforceUIPrefix;
    std::wstring BruteforceUISuffix;
    Data::Content::ContentNamespace const* BruteforceUIRecursiveBase = nullptr;
    bool BruteforceUIStart = false;

    void MatchNamespace(std::wstring_view fullName, std::wstring_view mangledName, Hasher& hasher)
    {
        if (auto const namespaces = G::Game.Content.GetNamespacesByName(mangledName))
        {
            auto const pos = fullName.find_last_of(L'.');
            auto const name = fullName.substr(pos + 1);
            auto const parentName = fullName.substr(0, pos);
            Data::Content::Mangle(parentName, (wchar_t*)mangledName.data(), 6, hasher);
            std::scoped_lock _(Lock);
            for (auto ns : *namespaces)
                if (ns->Parent && ns->Parent->Name == mangledName.substr(0, 5))
                    if (auto range = NamespaceResults.equal_range(ns); !std::ranges::contains(range.first, range.second, name, &decltype(NamespaceResults)::value_type::second))
                        NamespaceResults.emplace(ns, name);
            Show();
        }
    }
    void MatchObject(std::wstring_view name, std::wstring_view mangledName)
    {
        if (auto const objects = G::Game.Content.GetByName(mangledName))
        {
            std::scoped_lock _(Lock);
            for (auto object : *objects)
                if (auto range = ContentResults.equal_range(object); !std::ranges::contains(range.first, range.second, name, &decltype(ContentResults)::value_type::second))
                    ContentResults.emplace(object, name);
            Show();
        }
    }
    void Match(std::wstring_view name, std::wstring_view mangledName)
    {
        auto const namePos = name.find_last_of(L'.');
        if (auto const pos = mangledName.find(L'.'); pos != std::wstring_view::npos)
        {
            Hasher hasher;
            MatchNamespace(name.substr(0, namePos), mangledName.substr(0, pos), hasher);
            mangledName.remove_prefix(pos + 1);
        }
        MatchObject(name.substr(namePos + 1), mangledName);
    }
    void Match(std::wstring_view name)
    {
        Match(name, Data::Content::MangleFullName(name));
    }
    void MatchRecursively(std::wstring_view name)
    {
        ResultsPrefix.clear();
        while (true)
        {
            Match(name, Data::Content::MangleFullName(name));
            auto const pos = name.find_last_of(L'.');
            if (pos == std::wstring_view::npos)
                break;
            name = name.substr(0, pos);
        }
    }
    void Bruteforce(std::wstring_view prefix, std::wstring_view suffix, Data::Content::ContentNamespace const* recursiveBase, uint32 words)
    {
        Async.Run([this, nonRecursivePrefix = std::wstring(prefix), suffix = std::wstring(suffix), recursiveBase, words, objects = BruteforceObjects, namespaces = BruteforceNamespaces, recursively = BruteforceRecursively](Utils::Async::Context context)
        {
            context->SetIndeterminate();
            {
                std::scoped_lock _(Lock);
                BruteforceRecursiveActive = recursively;
                BruteforceRecursiveQueue.clear();
                BruteforceRecursiveProcessed.clear();
                BruteforceRecursiveSkipTo = nullptr;
            }

            std::set<std::wstring> uniqueDictionary;
            //dictionary.reserve(std::ranges::count(G::Config.BruteforceDictionary, L'\n') + 1);
            for (auto const& word : G::Config.BruteforceDictionary | std::views::split(L'\n'))
                uniqueDictionary.emplace(std::from_range, word);
            if (BruteforceDictionaryTryNamespaceNames)
                uniqueDictionary.insert_range(G::Config.ContentNamespaceNames | std::views::values);
            uniqueDictionary.erase(L"");
            if (BruteforceDictionaryTryLowercase)
            {
                for (auto copy = std::vector { std::from_range, uniqueDictionary }; auto& word : copy)
                {
                    word.front() = std::tolower(word.front());
                    uniqueDictionary.emplace(std::move(word));
                }
            }

            std::vector dictionary { std::from_range, uniqueDictionary };

            /* Decent optimization, but ultimately meaningless considering that the bulk of the time is spent elsewhere
            static auto nameHashInUse = []
            {
                std::wstring paddedName(8, L'=');
                auto result = std::make_unique<std::bitset<1 << 30>>();
                for (auto const& name : g_contentNamespacesByName | std::views::keys)
                {
                    name.copy(paddedName.data(), name.size());
                    result->set(std::byteswap(Data::Content::DemangleToNumber(paddedName)) >> 2);
                }
                return result;
            }();
            */

            auto process = [this, &suffix, &dictionary, objects, namespaces](Utils::Async::Context context, std::span<wchar_t> name, uint32 depth, std::span<wchar_t> mangledBuffer, Hasher& hasher, auto& generate_combinations) -> void
            {
                if (!depth)
                {
                    std::wstring_view nameView { name.data(), name.size() };
                    if (namespaces)
                    {
                        //if (nameHashInUse->test(std::byteswap((uint32)Data::Content::MangleToNumber(nameView)) >> 2))
                        {
                            Data::Content::Mangle(nameView, mangledBuffer.data(), 6, hasher);
                            MatchNamespace(nameView, { mangledBuffer.data(), 5 }, hasher);
                        }
                    }
                    if (objects)
                    {
                        nameView.remove_prefix(nameView.find_last_of(L'.') + 1);
                        //if (nameHashInUse->test(std::byteswap((uint32)Data::Content::MangleToNumber(nameView)) >> 2))
                        {
                            Data::Content::Mangle(nameView, mangledBuffer.data(), 6, hasher);
                            MatchObject(nameView, { mangledBuffer.data(), 5 });
                        }
                    }
                    return;
                }

                for (const auto& word : dictionary)
                {
                    CHECK_ASYNC;
                    auto const begin = name.begin();
                    auto end = name.end();
                    auto wordEnd = end + word.copy(&*end, 4096);
                    auto const suffixSize = suffix.size();
                    if (suffixSize) suffix.copy(&*wordEnd, 4096);
                    // PrefixWord
                    generate_combinations(context, { begin, wordEnd + suffixSize }, depth - 1, mangledBuffer, hasher, generate_combinations);
                    // PrefixWords
                    *wordEnd++ = L's';
                    if (suffixSize) suffix.copy(&*wordEnd, 4096);
                    generate_combinations(context, { begin, wordEnd + suffixSize }, depth - 1, mangledBuffer, hasher, generate_combinations);
                    // Prefix Word
                    *end++ = L' ';
                    wordEnd = end + word.copy(&*end, 4096);
                    if (suffixSize) suffix.copy(&*wordEnd, 4096);
                    generate_combinations(context, { begin, wordEnd + suffixSize }, depth - 1, mangledBuffer, hasher, generate_combinations);
                    // Prefix Words
                    *wordEnd++ = L's';
                    if (suffixSize) suffix.copy(&*wordEnd, 4096);
                    generate_combinations(context, { begin, wordEnd + suffixSize }, depth - 1, mangledBuffer, hasher, generate_combinations);
                }
            };

            auto generatePrefix = [this, nonRecursivePrefix, objects, namespaces, recursively](Data::Content::ContentNamespace const& ns, bool skipRecursiveQueue, auto& generatePrefix) -> std::experimental::generator<std::wstring>
            {
                if (!recursively)
                {
                    co_yield nonRecursivePrefix;
                    co_return;
                }

                while (!skipRecursiveQueue)
                {
                    Data::Content::ContentNamespace const* current = nullptr;
                    {
                        std::scoped_lock _(Lock);
                        if (!BruteforceRecursiveQueue.empty())
                        {
                            current = BruteforceRecursiveQueue.front();
                            BruteforceRecursiveQueue.pop_front();
                        }
                    }

                    if (!current)
                        break;

                    for (auto const& result : generatePrefix(*current, true, generatePrefix))
                        co_yield result;
                }

                std::wstring current;
                if (std::scoped_lock _(Lock); BruteforceRecursiveProcessed.emplace(&ns).second && (!BruteforceRecursiveSkipTo || BruteforceRecursiveSkipTo == &ns))
                {
                    BruteforceRecursiveSkipTo = nullptr;
                    if (objects && std::ranges::any_of(ns.Entries, [](auto const& object) { return !object->HasCorrectCustomName(); }) ||
                        namespaces && std::ranges::any_of(ns.Namespaces, [](auto const& ns) { return !ns->HasCorrectCustomName(); }))
                        current = std::format(L"{}.", ns.GetFullDisplayName(Data::Content::QueryPurpose::Demangle));
                }
                if (!current.empty())
                    co_yield current;

                for (auto const& child : ns.Namespaces)
                {
                    bool named;
                    {
                        std::scoped_lock _(Lock);
                        named = child->HasCorrectCustomName();
                    }
                    if (named)
                        for (auto const& result : generatePrefix(*child, false, generatePrefix))
                            co_yield result;
                }
            };

            context->SetTotal(dictionary.size());
            for (auto const& prefix : generatePrefix(recursiveBase ? *recursiveBase : *G::Game.Content.GetNamespaceRoot(), false, generatePrefix))
            {
                CHECK_ASYNC;
                context->Clear();
                {
                    std::scoped_lock _(UILock);
                    ResultsPrefix = prefix; // TODO: Store alongside results
                    BruteforceUIPrefix = prefix;
                    BruteforceUISuffix = suffix;
                }
                std::for_each(std::execution::par_unseq, dictionary.begin(), dictionary.end(), [context, &process, prefix, words](std::wstring const& word) mutable
                {
                    CHECK_ASYNC;
                    std::wstring mangledBuffer(Data::Content::MANGLE_FULL_NAME_BUFFER_SIZE, L'\0');
                    std::wstring nameBuffer(4096, L'\0');
                    auto const begin = nameBuffer.begin();
                    auto const end = begin + prefix.copy(nameBuffer.data(), nameBuffer.size());
                    Hasher hasher;
                    for (uint32 depth = 0; depth < words; ++depth)
                    {
                        CHECK_ASYNC;
                        auto wordEnd = end + word.copy(&*end, 4096);
                        process(context, { begin, wordEnd }, depth, mangledBuffer, hasher, process);
                        *wordEnd++ = L's';
                        process(context, { begin, wordEnd }, depth, mangledBuffer, hasher, process);
                    }
                    CHECK_ASYNC;
                    context->InterlockedIncrement();
                });
                CHECK_ASYNC;
            }
            context->Finish();
        });
    }
    bool CanSkipRecursiveBruteforceTo(Data::Content::ContentNamespace const& ns)
    {
        std::scoped_lock _(Lock);
        return Async.Current() && BruteforceRecursiveActive && !BruteforceRecursiveSkipTo && !BruteforceRecursiveProcessed.contains(&ns);
    }
    void SkipRecursiveBruteforceTo(Data::Content::ContentNamespace const& ns)
    {
        std::scoped_lock _(Lock);
        BruteforceRecursiveSkipTo = &ns;
    }
    void OpenBruteforceUI(std::wstring_view prefix, Data::Content::ContentNamespace const* recursiveBase, bool start = false, std::optional<bool> objects = { }, std::optional<bool> namespaces = { })
    {
        BruteforceUIPrefix = prefix;
        BruteforceUIRecursiveBase = recursiveBase;
        BruteforceUIStart = start;
        if (objects)
            BruteforceObjects = *objects;
        if (namespaces)
            BruteforceNamespaces = *namespaces;
        Show();
    }

    std::string Title() override { return "Demangle"; }
    void Draw() override
    {
        std::scoped_lock __(UILock);
        if (scoped::TabBar("Tabs"))
        {
            if (scoped::TabItem("Match Name List"))
            {
                static std::string names;
                I::SetNextItemWidth(-FLT_MIN);
                if (I::InputTextMultiline("##Names", &names, { -FLT_MIN, 120 + I::GetFrameHeight() }))
                    for (auto const& name : std::views::split(names, '\n'))
                        MatchRecursively(Utils::Encoding::FromUTF8(std::string(std::from_range, name) + "."));
            }
            if (scoped::TabItem("Bruteforce", nullptr, !BruteforceUIPrefix.empty() ? ImGuiTabItemFlags_SetSelected : 0))
            {
                static std::string dictionary;
                static std::wstring cachedDictionary;
                static std::set<std::wstring> uniqueDictionary;
                static auto updateDictionary = [](std::wstring_view words)
                {
                    G::Config.BruteforceDictionary = cachedDictionary = words;
                    dictionary = Utils::Encoding::ToUTF8(words);

                    uniqueDictionary.clear();
                    for (auto const& word : G::Config.BruteforceDictionary | std::views::split(L'\n'))
                        uniqueDictionary.emplace(std::from_range, word);
                    uniqueDictionary.erase(L"");
                };
                if (G::Config.BruteforceDictionary != cachedDictionary)
                    updateDictionary(G::Config.BruteforceDictionary);

                if (scoped::WithStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2()))
                if (scoped::TableDockRight("##DictionaryTable"))
                {
                    I::TableNextColumn();
                    I::SetNextItemWidth(-FLT_MIN);
                    if (I::InputTextMultiline("##Dictionary", &dictionary, { -FLT_MIN, 120 }))
                        updateDictionary(Utils::Encoding::FromUTF8(dictionary));

                    I::TableNextColumn();
                    I::AlignTextToFramePadding();
                    I::TextUnformatted("Dictionary:");

                    I::Text("<c=#8>Total Words: </c>%zu", std::ranges::count(G::Config.BruteforceDictionary, L'\n') + 1);
                    I::Text("<c=#8>Unique Words: </c>%zu", uniqueDictionary.size());

                    I::Separator();

                    if (I::Button("Deduplicate"))
                    {
                        std::vector<std::wstring> deduplicated;
                        deduplicated.reserve(uniqueDictionary.size());
                        for (auto const& word : G::Config.BruteforceDictionary | std::views::split(L'\n'))
                            if (std::wstring_view wordView { word }; !std::ranges::contains(deduplicated, wordView))
                                deduplicated.emplace_back(wordView);

                        updateDictionary(boost::algorithm::join(deduplicated, L"\n"));
                    }
                    I::SameLine();
                    if (I::Button("Sort"))
                    {
                        std::vector<std::wstring> sorted;
                        sorted.reserve(uniqueDictionary.size());
                        for (auto const& word : G::Config.BruteforceDictionary | std::views::split(L'\n'))
                            sorted.emplace_back(std::from_range, word);
                        std::ranges::stable_sort(sorted, [](std::wstring const& a, std::wstring const& b) { return _wcsicmp(a.c_str(), b.c_str()) < 0; });

                        updateDictionary(boost::algorithm::join(sorted, L"\n"));
                    }
                    I::Checkbox("Try Assigned Names", &BruteforceDictionaryTryNamespaceNames);
                    I::SetItemTooltip("Add all already assigned namespace names to the bruteforce dictionary.\nBest used with word count of 1.");
                    I::Checkbox("Try Lowercase", &BruteforceDictionaryTryLowercase);
                    I::SetItemTooltip("Duplicate all dictionary words with all lowercase letters.\nDoubles the time it takes to bruteforce.");
                }

                static std::string prefix, suffix;
                if (!BruteforceUIPrefix.empty())
                {
                    prefix = Utils::Encoding::ToUTF8(BruteforceUIPrefix);
                    BruteforceUIPrefix.clear();
                }
                if (!BruteforceUISuffix.empty())
                {
                    suffix = Utils::Encoding::ToUTF8(BruteforceUISuffix);
                    BruteforceUISuffix.clear();
                }
                I::SetNextItemWidth(-280);
                I::InputTextWithHint("##Prefix", "Starting.Path. / Prefix", &prefix);
                Controls::AsyncProgressBar(Async);
                I::SameLine();

                static int words = 2;
                I::SetNextItemWidth(70);
                I::DragInt("##Words", &words, 0.02f, 1, 100, "Words: %u");
                I::SameLine();

                I::SetNextItemWidth(70);
                I::InputTextWithHint("##Suffix", "Suffix", &suffix);
                I::SameLine();

                I::CheckboxButton(ICON_FA_FILE, BruteforceObjects, "Bruteforce Content Object Names", I::GetFrameHeight());
                I::SameLine(0, 0);
                I::CheckboxButton(ICON_FA_FOLDER, BruteforceNamespaces, "Bruteforce Content Namespace Names", I::GetFrameHeight());
                I::SameLine();

                I::CheckboxButton(ICON_FA_FOLDER_TREE, BruteforceRecursively, "Bruteforce Recursively", I::GetFrameHeight());
                I::SameLine();

                if (Async.Current() && !BruteforceUIStart)
                {
                    if (I::Button("Stop", { I::GetContentRegionAvail().x, 0 }))
                        Async.Run([](Utils::Async::Context context) { context->Finish(); });
                }
                else if (I::Button("Start", { I::GetContentRegionAvail().x, 0 }) || BruteforceUIStart)
                {
                    bool const old = BruteforceRecursively;
                    if (BruteforceUIRecursiveBase)
                        BruteforceRecursively = true;
                    Bruteforce(Utils::Encoding::FromUTF8(prefix), Utils::Encoding::FromUTF8(suffix), BruteforceUIRecursiveBase, words);
                    if (BruteforceUIRecursiveBase)
                        BruteforceRecursively = old;
                }
                BruteforceUIStart = false;
                BruteforceUIRecursiveBase = nullptr;
            }
        }

        std::scoped_lock ___(Lock);
        static auto processAction = Utils::Visitor::Overloaded
        {
            [this](ActionApply& action, bool undo)
            {
                auto [dest, name] = std::visit(Utils::Visitor::Overloaded
                {
                    [&](NamespaceResultType const& result) { return std::make_tuple(&G::Config.ContentNamespaceNames[result.first->GetFullName()], &result.second); },
                    [&](ContentResultType const& result) { return std::make_tuple(&G::Config.ContentObjectNames[*result.first->GetGUID()], &result.second); },
                }, action.Result);

                if (undo)
                {
                    if (*dest != *name)
                        return G::Notifications.AddTimed(5s, { .Type = Notification::Types::Error, .Text = "Undo failed: stored name no longer matches the name that was assigned by last action." }), false;

                    // Restore assigned name
                    *dest = std::exchange(action.OldName, L"");

                    // Restore all removed results for matching namespace/content
                    for (auto const& removedResult : action.RemovedResults)
                    {
                        std::visit(Utils::Visitor::Overloaded
                        {
                            [&](NamespaceResultType const& result) { NamespaceResults.emplace(result); },
                            [&](ContentResultType const& result) { ContentResults.emplace(result); },
                        }, removedResult);
                    }
                    action.RemovedResults.clear();
                }
                else
                {
                    // Replace name, remembering what it was prior to replacement
                    action.OldName = std::exchange(*dest, *name);

                    std::visit(Utils::Visitor::Overloaded
                    {
                        [&](NamespaceResultType const& result)
                        {
                            // Remove all other results for this namespace
                            while (true)
                            {
                                if (auto itr = std::ranges::find(NamespaceResults, result.first, &NamespaceResultType::first); itr != NamespaceResults.end())
                                {
                                    action.RemovedResults.emplace_back(*itr);
                                    NamespaceResults.erase(itr);
                                }
                                else
                                    break;
                            }

                            // Bruteforce this namespace next
                            BruteforceRecursiveQueue.emplace_back(result.first);
                        },
                        [&](ContentResultType const& result)
                        {
                            // Remove all other results for this content
                            while (true)
                            {
                                if (auto itr = std::ranges::find(ContentResults, result.first, &ContentResultType::first); itr != ContentResults.end())
                                {
                                    action.RemovedResults.emplace_back(*itr);
                                    ContentResults.erase(itr);
                                }
                                else
                                    break;
                            }
                        },
                    }, action.Result);
                }
                return true;
            },
            [this](ActionRemove& action, bool undo)
            {
                std::visit(Utils::Visitor::Overloaded
                {
                    [&](NamespaceResultType const& result)
                    {
                        if (undo)
                            NamespaceResults.emplace(result);
                        else if (auto const itr = std::ranges::find(NamespaceResults, result); itr != NamespaceResults.end())
                            NamespaceResults.erase(itr);
                    },
                    [&](ContentResultType const& result)
                    {
                        if (undo)
                            ContentResults.emplace(result);
                        else if (auto const itr = std::ranges::find(ContentResults, result); itr != ContentResults.end())
                            ContentResults.erase(itr);
                    },
                }, action.Result);
                return true;
            },
        };
        bool apply = false;
        if (I::Button("<c=#0F0>" ICON_FA_CHECK " Apply</c>"))
            apply = true;
        I::SameLine();
        if (I::Button("<c=#F00>" ICON_FA_XMARK " Clear</c>"))
        {
            while (!HistoryRedo.empty())
                HistoryRedo.pop();
            for (auto& result : ContentResults | std::views::reverse)
                HistoryUndo.emplace(ActionRemove { std::move(result) });
            for (auto& result : NamespaceResults | std::views::reverse)
                HistoryUndo.emplace(ActionRemove { std::move(result) });
            NamespaceResults.clear();
            ContentResults.clear();
        }
        I::SameLine(0, 20);
        if (scoped::Disabled(HistoryUndo.empty()))
        if (I::Button(ICON_FA_ARROW_ROTATE_LEFT " Undo"))
        {
            if (std::visit(std::bind_back(processAction, true), HistoryUndo.top()))
            {
                HistoryRedo.emplace(std::move(HistoryUndo.top()));
                HistoryUndo.pop();
            }
        }
        I::SameLine();
        if (scoped::Disabled(HistoryRedo.empty()))
        if (I::Button(ICON_FA_ARROW_ROTATE_RIGHT " Redo"))
        {
            if (std::visit(std::bind_back(processAction, false), HistoryRedo.top()))
            {
                HistoryUndo.emplace(std::move(HistoryRedo.top()));
                HistoryRedo.pop();
            }
        }
        I::SameLine(0, 20);
        static bool onlyUnnamed = true;
        I::Checkbox("Only Unnamed", &onlyUnnamed);
        if (scoped::WithStyleVar(ImGuiStyleVar_CellPadding, ImVec2()))
        if (scoped::WithStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2()))
        if (scoped::Table("Results", 3, ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY, { -FLT_MIN, -FLT_MIN }))
        {
            I::TableSetupColumn("##Actions", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize);
            I::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthFixed, 150);
            I::TableSetupColumn("Object", ImGuiTableColumnFlags_WidthStretch);
            I::TableSetupScrollFreeze(0, 1);
            I::TableHeadersRow();

            Hasher hasher;
            static std::wstring mangledPrefix(Data::Content::MANGLE_FULL_NAME_BUFFER_SIZE, L'\0');
            Data::Content::MangleFullName(ResultsPrefix, mangledPrefix.data(), mangledPrefix.size(), hasher);

            static auto filter = Utils::Visitor::Overloaded
            {
                [this](Data::Content::ContentNamespace const* ns, std::wstring const& name)
                {
                    if (ns->HasCorrectCustomName() && (onlyUnnamed || ns->GetDisplayName(Data::Content::QueryPurpose::Demangle) == name))
                        return true;
                    return false;
                },
                [this](Data::Content::ContentObject const* object, std::wstring const& name)
                {
                    if (object->HasCorrectCustomName() && (onlyUnnamed || object->GetDisplayName(Data::Content::QueryPurpose::Demangle) == name))
                        return true;
                    if (!ResultsPrefix.empty())
                        if (!object->GetFullName().starts_with({ mangledPrefix.data(), 5 }))
                            return true;
                    return false;
                }
            };
            std::erase_if(NamespaceResults, [](auto const& pair) { return filter(pair.first, pair.second); });
            std::erase_if(ContentResults, [](auto const& pair) { return filter(pair.first, pair.second); });
            ImGuiListClipper clipper;
            clipper.Begin(NamespaceResults.size() + ContentResults.size(), I::GetFrameHeight());
            std::vector<Action> actions;
            while (clipper.Step())
            {
                int drawn = 0;
                for (auto const& result : NamespaceResults | std::views::drop(clipper.DisplayStart) | std::views::take(clipper.DisplayEnd - clipper.DisplayStart))
                {
                    auto const& [ns, name] = result;
                    if (filter(ns, name))
                        continue;

                    scoped::WithID(&ns);
                    I::TableNextRow();

                    I::TableNextColumn();
                    if (I::Button("<c=#0F0>" ICON_FA_CHECK "</c>") || apply)
                        actions.emplace_back(ActionApply { result });
                    I::SameLine(0, 0);
                    if (I::Button("<c=#F00>" ICON_FA_XMARK "</c>"))
                        actions.emplace_back(ActionRemove { result });

                    I::TableNextColumn();
                    I::SetNextItemWidth(-FLT_MIN);
                    if (scoped::WithColorVar(ImGuiCol_Text, ns->CustomNameMatchesSiblings(name) ? I::GetColorU32(ImGuiCol_Text) : 0xFFCCDDFF))
                        I::InputTextReadOnly("##Name", Utils::Encoding::ToUTF8(name));

                    I::TableNextColumn();
                    Controls::ContentNamespaceButton(ns, ns);
                    ++drawn;
                }
                for (auto const& result : ContentResults | std::views::drop(std::max(0, clipper.DisplayStart - (int)NamespaceResults.size())) | std::views::take(clipper.DisplayEnd - clipper.DisplayStart - drawn))
                {
                    auto const& [object, name] = result;
                    if (filter(object, name))
                        continue;

                    scoped::WithID(&object);
                    I::TableNextRow();

                    I::TableNextColumn();
                    if (I::Button("<c=#0F0>" ICON_FA_CHECK "</c>") || apply)
                        actions.emplace_back(ActionApply { result });
                    I::SameLine(0, 0);
                    if (I::Button("<c=#F00>" ICON_FA_XMARK "</c>"))
                        actions.emplace_back(ActionRemove { result });

                    I::TableNextColumn();
                    I::SetNextItemWidth(-FLT_MIN);
                    I::InputTextReadOnly("##Name", Utils::Encoding::ToUTF8(name));

                    I::TableNextColumn();
                    Controls::ContentButton(object, object);
                }
            }
            for (auto& action : actions)
            {
                if (std::visit(std::bind_back(processAction, false), action))
                {
                    while (!HistoryRedo.empty())
                        HistoryRedo.pop();
                    HistoryUndo.emplace(std::move(action));
                }
            }
        }
    }
};

}

export namespace GW2Viewer::G::Windows { UI::Windows::Demangle Demangle; }
