#ifndef STATS_SNAPSHOT_H
#define STATS_SNAPSHOT_H

#include <cstdint>
#include <string>
#include <chrono>

namespace hcs {

/**
 * 统计数据快照
 * 用于持久化存储的时间序列数据点
 */
struct StatsSnapshot {
    int64_t timestamp;           // Unix 时间戳(秒)
    std::string timestampStr;    // 格式化时间字符串

    // 连接统计
    int64_t currentConnections;
    int64_t activeConnections;
    int64_t totalConnections;
    int64_t bytesReceived;
    int64_t bytesSent;

    // 线程池统计
    int32_t totalThreads;
    int32_t busyThreads;
    int32_t queueSize;
    int64_t completedTasks;

    // 性能指标
    double qps;
    double avgResponseMs;
    double successRate;

    // 请求统计
    int64_t totalRequests;
    int64_t successRequests;
    int64_t failedRequests;

    // 内存池统计
    int64_t totalMemoryBlocks;
    int64_t allocatedMemoryBlocks;
    int64_t freeMemoryBlocks;

    StatsSnapshot()
        : timestamp(0)
        , currentConnections(0)
        , activeConnections(0)
        , totalConnections(0)
        , bytesReceived(0)
        , bytesSent(0)
        , totalThreads(0)
        , busyThreads(0)
        , queueSize(0)
        , completedTasks(0)
        , qps(0.0)
        , avgResponseMs(0.0)
        , successRate(100.0)
        , totalRequests(0)
        , successRequests(0)
        , failedRequests(0)
        , totalMemoryBlocks(0)
        , allocatedMemoryBlocks(0)
        , freeMemoryBlocks(0) {}
};

/**
 * 存储后端类型
 */
enum class StorageBackend {
    CSV,
    SQLITE,
    INFLUXDB
};

/**
 * 持久化配置
 */
struct PersistenceConfig {
    StorageBackend backend = StorageBackend::CSV;

    // 通用配置
    std::string dataPath = "data/stats";
    int retentionDays = 7;              // 数据保留天数
    int snapshotIntervalSec = 60;       // 快照间隔(秒)

    // SQLite 配置
    std::string sqliteDbFile = "stats.db";

    // InfluxDB 配置
    std::string influxUrl = "http://localhost:8086";
    std::string influxToken = "";
    std::string influxOrg = "hcs";
    std::string influxBucket = "stats";

    // CSV 配置
    std::string csvFilePrefix = "stats_";
};

/**
 * 字符串转存储后端类型
 */
inline StorageBackend stringToStorageBackend(const std::string& str) {
    if (str == "csv" || str == "CSV") return StorageBackend::CSV;
    if (str == "sqlite" || str == "SQLITE" || str == "SQLite") return StorageBackend::SQLITE;
    if (str == "influxdb" || str == "INFLUXDB" || str == "InfluxDB") return StorageBackend::INFLUXDB;
    return StorageBackend::CSV;
}

/**
 * 存储后端类型转字符串
 */
inline std::string storageBackendToString(StorageBackend backend) {
    switch (backend) {
        case StorageBackend::CSV: return "CSV";
        case StorageBackend::SQLITE: return "SQLite";
        case StorageBackend::INFLUXDB: return "InfluxDB";
        default: return "Unknown";
    }
}

} // namespace hcs

#endif // STATS_SNAPSHOT_H
