#ifndef INFLUXDB_STORAGE_H
#define INFLUXDB_STORAGE_H

#include "stats_storage.h"
#include <mutex>
#include <string>

namespace hcs {

/**
 * InfluxDB 存储（存根实现，待完善）
 * TODO: 实现完整的 InfluxDB v2 写入/查询支持
 */
class InfluxdbStorage : public StatsStorage {
public:
    InfluxdbStorage();
    ~InfluxdbStorage() override;

    bool init(const PersistenceConfig& config) override;
    bool saveSnapshot(const StatsSnapshot& snapshot) override;
    std::vector<StatsSnapshot> querySnapshots(
        int64_t startTime,
        int64_t endTime,
        size_t maxPoints = 0) override;
    int64_t cleanupExpired(int retentionDays) override;
    std::string getName() const override { return "InfluxDB"; }

private:
    PersistenceConfig config_;
    mutable std::mutex mutex_;
    bool initialized_;
};

} // namespace hcs

#endif // INFLUXDB_STORAGE_H
