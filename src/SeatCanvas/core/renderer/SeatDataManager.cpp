//
//  SeatDataManager.cpp
//  SeatCanvas
//
//  Created by king on 2026/05/23.
//

#include "SeatDataManager.hpp"

#include <cmath>

#include <nlohmann/json.hpp>

#include "core/Log.hpp"
#include <tgfx/core/Rect.h>

#include "core/renderer/BaseMapMeshBuilder.hpp"
#include "core/style/SeatRenderStyleKey.hpp"
#include "core/style/SeatStyleAtlasManager.hpp"
#include "core/style/SeatStyleConfigJSONHelper.hpp"

namespace kk::renderer {

SeatDataManager::SeatDataManager(SeatStyleAtlasManager *atlasManager)
    : _atlasManager(atlasManager) {
}

bool SeatDataManager::setSeatData(const std::string &zoneId, const std::vector<kk::SeatData> &seats) {
    if (zoneId.empty()) {
        return false;
    }

    if (auto oldIter = _zoneSeatEntries.find(zoneId); oldIter != _zoneSeatEntries.end()) {
        _totalSeatCount -= oldIter->second.seats.size();
        for (const auto &seat : oldIter->second.seats) {
            _seatIndexById.erase(seat.seatId);
            _selectedSeatIds.erase(seat.seatId);
        }
    }

    ZoneSeatEntry entry = {};
    entry.seats.reserve(seats.size());
    for (const auto &seat : seats) {
        if (!seat.isValid()) {
            continue;
        }
        entry.seats.push_back(seat);
    }

    const size_t validCount = entry.seats.size();
    entry.statuses.assign(validCount, 0);
    entry.selected.assign(validCount, 0);

    _seatIndexById.reserve(_seatIndexById.size() + validCount);
    const bool hasSelectedIds = !_selectedSeatIds.empty();
    for (size_t index = 0; index < validCount; ++index) {
        const auto &seatId = entry.seats[index].seatId;
        _seatIndexById[seatId] = SeatLocation{zoneId, index};
        if (hasSelectedIds && _selectedSeatIds.find(seatId) != _selectedSeatIds.end()) {
            entry.selected[index] = 1;
        }
    }

    _totalSeatCount += validCount;
    _zoneSeatEntries[zoneId] = std::move(entry);
    ++_dataVersion;

    return true;
}

bool SeatDataManager::clearSeatData() {
    if (_zoneSeatEntries.empty() && _seatIndexById.empty() && _selectedSeatIds.empty()) {
        return false;
    }
    _zoneSeatEntries.clear();
    _seatIndexById.clear();
    _selectedSeatIds.clear();
    _totalSeatCount = 0;
    ++_dataVersion;
    return true;
}

void SeatDataManager::registerPricecodes(const std::vector<std::string> &pricecodes) {
    _pricecodes = pricecodes;
    _pricecodeToIndex.clear();
    _pricecodeToIndex.reserve(pricecodes.size());
    for (size_t index = 0; index < pricecodes.size(); ++index) {
        if (pricecodes[index].empty()) {
            continue;
        }
        _pricecodeToIndex.emplace(pricecodes[index], static_cast<uint16_t>(index));
    }
    if (_atlasManager && _atlasManager->getUVOffsetCount() > 0) {
        rebuildStyleKeyLookup();
    }
}

uint16_t SeatDataManager::pricecodeIndexForCode(const std::string &pricecode) const {
    return resolvePricecodeIndex(_pricecodeToIndex, pricecode);
}

bool SeatDataManager::updateSeatStatuses(const std::vector<kk::SeatStatusUpdate> &updates) {
    if (updates.empty()) {
        return false;
    }

    bool changed = false;
    for (const auto &update : updates) {
        if (update.seatId.empty()) {
            continue;
        }
        auto locationIter = _seatIndexById.find(update.seatId);
        if (locationIter == _seatIndexById.end()) {
            continue;
        }
        auto zoneIter = _zoneSeatEntries.find(locationIter->second.zoneId);
        if (zoneIter == _zoneSeatEntries.end()) {
            continue;
        }
        if (locationIter->second.index >= zoneIter->second.statuses.size()) {
            continue;
        }
        zoneIter->second.statuses[locationIter->second.index] = update.status;
        changed = true;
    }

    if (changed) {
        ++_dataVersion;
    }
    return changed;
}

bool SeatDataManager::updateSeatStatusesForZone(const std::string &zoneId, const uint32_t *statuses, size_t count) {
    if (zoneId.empty() || statuses == nullptr || count == 0) {
        return false;
    }

    auto zoneIter = _zoneSeatEntries.find(zoneId);
    if (zoneIter == _zoneSeatEntries.end()) {
        return false;
    }
    if (count != zoneIter->second.seats.size()) {
        return false;
    }

    zoneIter->second.statuses.assign(statuses, statuses + count);
    ++_dataVersion;
    return true;
}

void SeatDataManager::setSelectedSeatIds(const std::vector<std::string> &seatIds) {
    for (const auto &oldSeatId : _selectedSeatIds) {
        setSeatSelectedFlag(oldSeatId, false);
    }
    _selectedSeatIds.clear();
    _selectedSeatIds.reserve(seatIds.size());
    for (const auto &seatId : seatIds) {
        _selectedSeatIds.insert(seatId);
        setSeatSelectedFlag(seatId, true);
    }
    ++_dataVersion;
}

bool SeatDataManager::updateSelectedSeatIds(const std::vector<std::string> &added, const std::vector<std::string> &removed) {
    if (added.empty() && removed.empty()) {
        return false;
    }

    for (const auto &seatId : removed) {
        if (_selectedSeatIds.erase(seatId) > 0) {
            setSeatSelectedFlag(seatId, false);
        }
    }
    for (const auto &seatId : added) {
        if (!seatId.empty()) {
            if (_selectedSeatIds.insert(seatId).second) {
                setSeatSelectedFlag(seatId, true);
            }
        }
    }
    ++_dataVersion;
    return true;
}

bool SeatDataManager::setStyleIdToConfig(const std::unordered_map<std::string, std::shared_ptr<SeatStyleConfig>> &styleIdToConfig) {
    _registeredStyleIdToConfig = styleIdToConfig;
    auto changed = _atlasManager->setStyleIdToConfigs(styleIdToConfig);
    if (changed) {
        _uvIndexByStyleKey.clear();
        ++_dataVersion;
    }
    return changed;
}

bool SeatDataManager::setStyleKeyToConfigFromJSON(const void *bytes, size_t len) {
    if (!bytes || len == 0) {
        return setStyleIdToConfig({});
    }

    const auto *begin = reinterpret_cast<const char *>(bytes);
    const auto *end = begin + len;
    auto json = nlohmann::json::parse(begin, end, nullptr, false);
    if (json.is_discarded()) {
        SC_LOG_ERROR("Invalid JSON format");
        return false;
    }

    if (!json.is_array()) {
        SC_LOG_ERROR("Invalid JSON: expected array");
        return false;
    }

    std::unordered_map<std::string, std::shared_ptr<SeatStyleConfig>> styleIdToConfig = {};
    styleIdToConfig.reserve(json.size());

    for (const auto &entry : json) {
        if (!entry.contains("key") || !entry.contains("config")) {
            SC_LOG_ERROR("Invalid JSON entry: missing 'key' or 'config'");
            continue;
        }

        if (!entry["key"].is_string()) {
            SC_LOG_ERROR("Invalid JSON entry: 'key' is not a string");
            continue;
        }

        auto styleId = entry["key"].get<std::string>();
        if (styleId.empty()) {
            SC_LOG_ERROR("Invalid JSON entry: styleId is empty");
            continue;
        }

        if (!entry["config"].is_object()) {
            SC_LOG_ERROR("Invalid JSON entry: 'config' is not an object");
            continue;
        }

        std::shared_ptr<SeatStyleConfig> config = nullptr;
        entry["config"].get_to(config);
        if (!config) {
            SC_LOG_ERROR("Failed to parse config");
            continue;
        }

        styleIdToConfig[std::move(styleId)] = std::move(config);
    }

    return setStyleIdToConfig(styleIdToConfig);
}

void SeatDataManager::rebuildStyleKeyLookup() {
    _uvIndexByStyleKey.clear();
    if (_registeredStyleIdToConfig.empty()) {
        ++_dataVersion;
        return;
    }

    _uvIndexByStyleKey.reserve(_registeredStyleIdToConfig.size());
    for (const auto &entry : _registeredStyleIdToConfig) {
        auto parsed = parseSeatStyleId(entry.first);
        if (!parsed.has_value()) {
            continue;
        }

        uint16_t pricecodeIndex = kNoPricecodeIndex;
        if (!parsed->pricecode.empty()) {
            auto pricecodeIter = _pricecodeToIndex.find(parsed->pricecode);
            if (pricecodeIter == _pricecodeToIndex.end()) {
                continue;
            }
            pricecodeIndex = pricecodeIter->second;
        }

        auto uvIndex = _atlasManager->getUVOffsetIndex(entry.first);
        if (uvIndex < 0) {
            continue;
        }

        SeatRenderStyleKey styleKey{pricecodeIndex, parsed->status, parsed->selected};
        _uvIndexByStyleKey[styleKey] = uvIndex;
    }
    ++_dataVersion;
}

SeatDataManager::CollectResult SeatDataManager::collectVisibleSeatInstances(
    const tgfx::Rect &visibleOriginalRect,
    BaseMapMeshBuilder *meshBuilder,
    float seatSize) const {

    CollectResult result = {};

    if (!meshBuilder || visibleOriginalRect.isEmpty() || _zoneSeatEntries.empty() || _uvIndexByStyleKey.empty()) {
        return result;
    }

    std::vector<size_t> visibleZoneIndices = {};
    meshBuilder->findVisibleZoneIndices(visibleOriginalRect, visibleZoneIndices);
    if (visibleZoneIndices.empty()) {
        return result;
    }

    const auto &zoneMeshInfos = meshBuilder->getZoneMeshInfos();

    struct VisibleZoneRef {
        const ZoneMeshInfo *zone = {nullptr};
        const ZoneSeatEntry *entry = {nullptr};
    };

    std::vector<VisibleZoneRef> matchedZones = {};
    matchedZones.reserve(visibleZoneIndices.size());
    size_t estimatedSeatCount = 0;
    for (size_t zoneIndex : visibleZoneIndices) {
        const auto &zone = zoneMeshInfos[zoneIndex];
        if (!zone) {
            continue;
        }
        auto iter = _zoneSeatEntries.find(zone->zoneId);
        if (iter == _zoneSeatEntries.end() || iter->second.seats.empty()) {
            continue;
        }
        matchedZones.push_back(VisibleZoneRef{zone.get(), &iter->second});
        estimatedSeatCount += iter->second.seats.size();
    }

    if (matchedZones.empty()) {
        return result;
    }

    std::vector<SeatInstanceData> instances = {};
    instances.reserve(estimatedSeatCount);

    const float visLeft = visibleOriginalRect.left;
    const float visTop = visibleOriginalRect.top;
    const float visRight = visibleOriginalRect.right;
    const float visBottom = visibleOriginalRect.bottom;
    const bool hasSelectedSeats = !_selectedSeatIds.empty();
    const bool validSeatSize = seatSize > 0.0f;
    static constexpr double kDegToRad = M_PI / 180.0;

    bool hasCachedKey = false;
    SeatRenderStyleKey cachedStyleKey = {};
    int32_t cachedUvIndex = -1;

    size_t renderedZoneCount = 0;
    for (const auto &matched : matchedZones) {
        const auto &seats = matched.entry->seats;
        const auto &statuses = matched.entry->statuses;
        const auto &selectedFlags = matched.entry->selected;
        const bool partial = !visibleOriginalRect.contains(matched.zone->fillBounds);
        const size_t instanceCountBefore = instances.size();

        if (partial && !validSeatSize) {
            continue;
        }

        for (size_t index = 0; index < seats.size(); ++index) {
            const auto &seat = seats[index];
            if (partial && !(seat.x < visRight && visLeft < seat.x + seatSize && seat.y < visBottom && visTop < seat.y + seatSize)) {
                continue;
            }

            const uint32_t status = index < statuses.size() ? statuses[index] : 0;
            const bool selected = hasSelectedSeats && index < selectedFlags.size() && selectedFlags[index] != 0;
            const SeatRenderStyleKey styleKey{seat.pricecodeIndex, status, selected};

            int32_t uvIndex = -1;
            if (hasCachedKey && styleKey == cachedStyleKey) {
                uvIndex = cachedUvIndex;
            } else {
                auto uvIter = _uvIndexByStyleKey.find(styleKey);
                uvIndex = (uvIter != _uvIndexByStyleKey.end()) ? uvIter->second : -1;
                cachedStyleKey = styleKey;
                cachedUvIndex = uvIndex;
                hasCachedKey = true;
            }

            if (uvIndex < 0) {
                continue;
            }

            const float rotationRad = static_cast<float>(seat.rotation * kDegToRad);
            instances.emplace_back(seat.x, seat.y, uvIndex, rotationRad);
        }

        if (instances.size() > instanceCountBefore) {
            renderedZoneCount++;
        }
    }

    result.instances = std::move(instances);
    result.zoneCount = renderedZoneCount;
    return result;
}

const std::vector<kk::SeatData> *SeatDataManager::getSeatDataForZone(const std::string &zoneId) const {
    auto iter = _zoneSeatEntries.find(zoneId);
    if (iter == _zoneSeatEntries.end()) {
        return nullptr;
    }
    return &iter->second.seats;
}

size_t SeatDataManager::getZoneCount() const {
    return _zoneSeatEntries.size();
}

size_t SeatDataManager::getTotalSeatCount() const {
    return _totalSeatCount;
}

uint64_t SeatDataManager::getDataVersion() const {
    return _dataVersion;
}

void SeatDataManager::setSeatSelectedFlag(const std::string &seatId, bool selected) {
    auto locationIter = _seatIndexById.find(seatId);
    if (locationIter == _seatIndexById.end()) {
        return;
    }
    auto zoneIter = _zoneSeatEntries.find(locationIter->second.zoneId);
    if (zoneIter == _zoneSeatEntries.end()) {
        return;
    }
    auto &selectedFlags = zoneIter->second.selected;
    if (locationIter->second.index < selectedFlags.size()) {
        selectedFlags[locationIter->second.index] = selected ? 1 : 0;
    }
}

};  // namespace kk::renderer
