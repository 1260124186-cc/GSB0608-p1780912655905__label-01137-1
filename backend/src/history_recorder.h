#ifndef HISTORY_RECORDER_H
#define HISTORY_RECORDER_H

#include <string>
#include <vector>
#include <thread>
#include <mutex>
#include <atomic>
#include <chrono>
#include <fstream>
#include <memory>
#include <condition_variable>
#include "http_handler.h"

namespace hcs {

/**
 * 持久化后端类型
 */
enum class HistoryBackend {
    CSV,       // 写入 CSV 文件
    SQLITE,    // 写入 SQLite (需 SQLite3)
    INFLUXDB   // 通过 HTTP 写入 InfluxDB
};

/**
 * 历史快照（每分钟一条）
 */
struct HistorySnapshot {
    int64_t timestamp;          // Unix 时间戳（秒）
    double qps;                 // 每秒请求数
    int64_t connections;        // 当前连接数
    int64_t active_connections; // 活跃连接数
    int64_t queue_size;         // 线程池任务队列长度
    int64_t busy_threads;       // 忙碌线程数
    double avg_response_ms;     // 平均响应时间
    double success_rate;        // 成功率
    int64_t total_requests;     // 总请求数
    int64_t bytes_received;     // 累计接收字节数
    int64_t bytes_sent;         // 累计发送字节数
};

/**
 * 历史持久化配置
 */
struct HistoryConfig {
    bool enabled = true;
    HistoryBackend backend = HistoryBackend::CSV;
    int interval_seconds = 60;          // 写入间隔（秒，默认每分钟）
    int retention_days = 7;             // 数据保留天数（默认 7 天）

    // CSV 配置
    std::string csv_path = "data/history.csv";

    // SQLite 配置
    std::string sqlite_path = "data/history.db";

    // InfluxDB 配置
    std::string influx_url = "http://localhost:8086";
    std::string influx_org = "hcs";
    std::string influx_bucket = "metrics";
    std::string influx_token;
    std::string influx_measurement = "server_stats";
};

/**
 * 历史数据记录器
 *
 * 启动后台线程，每隔 interval_seconds 抓取一次 stats 快照，
 * 并按所配置的后端持久化（CSV / SQLite / InfluxDB）。
 * 同时按 retention_days 周期性清理过期数据。
 */
class HistoryRecorder {
public:
    static HistoryRecorder& getInstance();

    HistoryRecorder(const HistoryRecorder&) = delete;
    HistoryRecorder& operator=(const HistoryRecorder&) = delete;

    /**
     * 初始化并启动后台采集线程
     */
    bool start(const HistoryConfig& config);

    /**
     * 停止后台采集
     */
    void stop();

    /**
     * 解析后端字符串
     */
    static HistoryBackend parseBackend(const std::string& s);
    static std::string backendToString(HistoryBackend b);

    /**
     * 查询历史数据
     * @param fromTs 起始时间戳（含），秒
     * @param toTs   结束时间戳（含），秒
     * @param maxPoints 最多返回点数，超过则均匀采样
     */
    std::vector<HistorySnapshot> query(int64_t fromTs, int64_t toTs,
                                       size_t maxPoints = 500);

    /**
     * 当前配置（只读）
     */
    const HistoryConfig& getConfig() const { return config_; }

    bool isRunning() const { return running_.load(std::memory_order_acquire); }

private:
    HistoryRecorder() = default;
    ~HistoryRecorder();

    void workerLoop();
    HistorySnapshot captureSnapshot();

    // 写入分发
    void writeSnapshot(const HistorySnapshot& snap);
    void writeCsv(const HistorySnapshot& snap);
    void writeInflux(const HistorySnapshot& snap);
    void writeSqlite(const HistorySnapshot& snap);

    // 查询分发
    std::vector<HistorySnapshot> queryCsv(int64_t fromTs, int64_t toTs);
    std::vector<HistorySnapshot> querySqlite(int64_t fromTs, int64_t toTs);
    std::vector<HistorySnapshot> queryInflux(int64_t fromTs, int64_t toTs);

    // 数据保留策略
    void enforceRetention();
    void enforceRetentionCsv(int64_t cutoffTs);
    void enforceRetentionSqlite(int64_t cutoffTs);

    // 工具
    bool ensureParentDir(const std::string& path);
    static std::string trim(const std::string& s);

    HistoryConfig config_;
    std::atomic<bool> running_{false};
    std::thread worker_;
    std::mutex cvMutex_;
    std::condition_variable cv_;

    std::mutex fileMutex_;  // 保护 CSV/SQLite 文件操作
    int64_t lastRetentionTs_ = 0;
};

/**
 * 注册历史相关 API 路由
 */
void registerHistoryRoutes(HttpHandler& handler);

} // namespace hcs

#endif // HISTORY_RECORDER_H
