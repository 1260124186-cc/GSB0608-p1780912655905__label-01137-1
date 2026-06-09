#include "influxdb_storage.h"
#include "logger.h"

namespace hcs {

InfluxdbStorage::InfluxdbStorage()
    : initialized_(false) {
}

InfluxdbStorage::~InfluxdbStorage() = default;

bool InfluxdbStorage::init(const PersistenceConfig& config) {
    config_ = config;

    LOG_WARN("InfluxDB storage is not yet implemented. Stats will NOT be persisted.");
    LOG_WARN("  URL: " + config_.influxUrl);
    LOG_WARN("  Org: " + config_.influxOrg);
    LOG_WARN("  Bucket: " + config_.influxBucket);
    LOG_WARN("Please use CSV or SQLite storage for now.");

    initialized_ = true;
    return true;
}

bool InfluxdbStorage::saveSnapshot(const StatsSnapshot& snapshot) {
    (void)snapshot;

    if (!initialized_) {
        return false;
    }

    static bool warned_ = false;
    if (!warned_) {
        LOG_WARN("InfluxDB saveSnapshot: not implemented, dropping snapshot");
        warned_ = true;
    }

    return true;
}

std::vector<StatsSnapshot> InfluxdbStorage::querySnapshots(
        int64_t startTime,
        int64_t endTime,
        size_t maxPoints) {
    (void)startTime;
    (void)endTime;
    (void)maxPoints;

    LOG_WARN("InfluxDB querySnapshots: not implemented, returning empty result");
    return {};
}

int64_t InfluxdbStorage::cleanupExpired(int retentionDays) {
    (void)retentionDays;

    LOG_WARN("InfluxDB cleanupExpired: not implemented");
    return 0;
}

} // namespace hcs
