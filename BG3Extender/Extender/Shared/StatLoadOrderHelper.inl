#include <Extender/Shared/StatLoadOrderHelper.h>
#include <Extender/Shared/ExtensionState.h>
#include <regex>

BEGIN_NS(stats)

void StatLoadOrderHelper::OnLoadStarted()
{
    loadingStats_ = true;
    statLastTxtMod_ = FixedString{};
    statsEntryToModMap_.clear();
    statsEntriesByIndex_.clear();
    UpdateModDirectoryMap();
}

void StatLoadOrderHelper::OnLoadFinished()
{
    OnStatFileOpened();

    for (auto const& kv : GetStaticSymbols().GetStats()->PreParsedDataBufferMap) {
        statsEntryToModMap_.insert_or_assign(kv.Key, statsEntriesByIndex_[(uint32_t)kv.Value]);
    }

    statsEntriesByIndex_.clear();
    loadingStats_ = false;
}

void StatLoadOrderHelper::UpdateModDirectoryMap()
{
    std::unique_lock _(modMapMutex_);
    modDirectoryToModMap_.clear();

    auto modManager = gExtender->GetCurrentExtensionState()->GetModManager();
    if (modManager) {
        for (auto const& mod : modManager->LoadOrderedModules) {
           modDirectoryToModMap_.insert(std::make_pair(mod.Info.Directory, mod.Info.ModuleUUIDString));
        }
    }
}

void StatLoadOrderHelper::OnStatFileOpened()
{
    // This runs for every stats file, so avoid going through PreParsedDataBufferMap here
    auto const& bufs = GetStaticSymbols().GetStats()->PreParsedDataBuffers;
    for (uint32_t i = 0; i < bufs.size(); i++) {
        if (i == statsEntriesByIndex_.size()) {
            statsEntriesByIndex_.push_back({
                .FirstMod = statLastTxtMod_,
                .LastMod = statLastTxtMod_,
                .PreParseBuf = bufs[i]
            });
        } else if (statsEntriesByIndex_[i].PreParseBuf != bufs[i]) {
            statsEntriesByIndex_[i].LastMod = statLastTxtMod_;
            statsEntriesByIndex_[i].PreParseBuf = bufs[i];
        }
    }
}

static std::regex sStatPathRegex(".*/Public/(.*)/Stats/Generated/.*.txt$");

void StatLoadOrderHelper::OnStatFileOpened(Path const& path)
{
    if (!loadingStats_) return;

    std::cmatch match;
    if (std::regex_match(path.FullPath.c_str(), match, sStatPathRegex)) {
        std::unique_lock lock(modMapMutex_);

        auto modIt = modDirectoryToModMap_.find(match[1].str().c_str());
        if (modIt != modDirectoryToModMap_.end()) {
            OnStatFileOpened();
            statLastTxtMod_ = modIt->second;
        } else {
            WARN("Unable to resolve mod while loading stats .txt: %s", path.FullPath.c_str());
        }
    }
}

StatLoadOrderHelper::StatsEntryModMapping const* StatLoadOrderHelper::GetStatsEntryMod(FixedString statId) const
{
    auto entryIt = statsEntryToModMap_.find(statId);
    if (entryIt != statsEntryToModMap_.end()) {
        return &entryIt->second;
    } else {
        return nullptr;
    }
}

std::vector<Object*> StatLoadOrderHelper::GetStatsLoadedBefore(FixedString modId) const
{
    std::unordered_set<FixedString> modsLoadedBefore;
    auto state = gExtender->GetCurrentExtensionState();
    if (!state) return {};

    bool modIdFound{ false };
    for (auto const& mod : state->GetModManager()->LoadOrderedModules) {
        modsLoadedBefore.insert(mod.Info.ModuleUUIDString);
        if (mod.Info.ModuleUUIDString == modId) {
            modIdFound = true;
            break;
        }
    }

    if (!modIdFound) {
        OsiError("Couldn't fetch stat entry list - mod " << modId << " is not loaded.");
        return {};
    }

    std::vector<Object*> statsLoadedBefore;
    auto stats = GetStaticSymbols().GetStats();
    for (auto object : stats->Objects.Values) {
        auto statEntryMod = GetStatsEntryMod(object->Name);
        if (statEntryMod && modsLoadedBefore.find(statEntryMod->LastMod) != modsLoadedBefore.end()) {
            statsLoadedBefore.push_back(object);
        }
    }

    return statsLoadedBefore;
}


END_NS()
