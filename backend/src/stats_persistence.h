#ifndef STATS_PERSISTENCE_H
#define STATS_PERSISTENCE_H

#include <string>
#include <vector>
#include <mutex>
#include <thread>
#include <atomic>
#include <memory>
#include <cstdint>
#include <unordered_map>

namespace hcs {

struct StatsSnapshot {
    std::string timestamp;
    double qps = 0;
    double avgResponseMs = 0;
    double successRate = 100;
    int64_t currentConnections = 0;
    int64_t activeConnections = 0;
    int64_t totalConnections = 0;
    int64_t busyThreads = 0;
    int64_t queueSize = 0;
    int64_t totalBlocks = 0;
    int64_t allocatedBlocks = 0;
    int64_t freeBlocks = 0;
    int64_t totalRequests = 0;
    int64_t successRequests = 0;
    int64_t failedRequests = 0;
};

struct PersistenceConfig {
    std::string backend = "csv";
    int retentionDays = 7;
    int snapshotIntervalSeconds = 60;
    std::string sqlitePath = "./data/stats.db";
    std::string csvPath = "./data/stats.csv";
    std::string influxdbUrl = "http://localhost:8086";
    std::string influxdbToken;
    std::string influxdbOrg = "hcs";
    std::string influxdbBucket = "stats";
};

class PersistenceBackend {
public:
    virtual ~PersistenceBackend() = default;
    virtual bool init() = 0;
    virtual bool store(const StatsSnapshot& snapshot) = 0;
    virtual std::vector<StatsSnapshot> query(const std::string& start, const std::string& end) = 0;
    virtual bool cleanup(int retentionDays) = 0;
    virtual std::string name() const = 0;
};

class CSVBackend : public PersistenceBackend {
public:
    explicit CSVBackend(const std::string& path);
    bool init() override;
    bool store(const StatsSnapshot& snapshot) override;
    std::vector<StatsSnapshot> query(const std::string& start, const std::string& end) override;
    bool cleanup(int retentionDays) override;
    std::string name() const override { return "csv"; }
private:
    std::string path_;
    std::mutex mutex_;
    bool headerWritten_ = false;
};

#ifdef USE_SQLITE
class SQLiteBackend : public PersistenceBackend {
public:
    explicit SQLiteBackend(const std::string& path);
    ~SQLiteBackend() override;
    SQLiteBackend(const SQLiteBackend&) = delete;
    SQLiteBackend& operator=(const SQLiteBackend&) = delete;
    bool init() override;
    bool store(const StatsSnapshot& snapshot) override;
    std::vector<StatsSnapshot> query(const std::string& start, const std::string& end) override;
    bool cleanup(int retentionDays) override;
    std::string name() const override { return "sqlite"; }
private:
    std::string path_;
    void* db_ = nullptr;
    std::mutex mutex_;
};
#endif

class InfluxDBBackend : public PersistenceBackend {
public:
    InfluxDBBackend(const std::string& url, const std::string& token,
                    const std::string& org, const std::string& bucket);
    bool init() override;
    bool store(const StatsSnapshot& snapshot) override;
    std::vector<StatsSnapshot> query(const std::string& start, const std::string& end) override;
    bool cleanup(int retentionDays) override;
    std::string name() const override { return "influxdb"; }
private:
    bool sendHttpRequest(const std::string& method, const std::string& path,
                         const std::string& contentType, const std::string& body,
                         std::string& response);
    void parseUrl(const std::string& url);
    std::string url_;
    std::string token_;
    std::string org_;
    std::string bucket_;
    std::string host_;
    int port_ = 8086;
    std::mutex mutex_;
};

class StatsPersistence {
public:
    static StatsPersistence& getInstance();

    StatsPersistence(const StatsPersistence&) = delete;
    StatsPersistence& operator=(const StatsPersistence&) = delete;

    void init(const PersistenceConfig& config);
    void start();
    void stop();

    std::vector<StatsSnapshot> query(const std::string& start, const std::string& end);
    PersistenceConfig getConfig() const;
    bool updateConfig(const PersistenceConfig& config);
    bool isRunning() const { return running_.load(); }

private:
    StatsPersistence() = default;
    ~StatsPersistence();

    void snapshotThreadFunc();
    void cleanupThreadFunc();
    StatsSnapshot takeSnapshot();
    std::unique_ptr<PersistenceBackend> createBackend(const PersistenceConfig& config);

    std::unique_ptr<PersistenceBackend> backend_;
    PersistenceConfig config_;
    std::atomic<bool> running_{false};
    std::atomic<bool> initialized_{false};
    std::thread snapshotThread_;
    std::thread cleanupThread_;
    mutable std::mutex mutex_;
};

void registerPersistenceRoutes(class HttpHandler& handler);

std::unordered_map<std::string, std::string> parseSimpleJson(const std::string& json);
std::string snapshotToJson(const StatsSnapshot& s);

} // namespace hcs

#endif // STATS_PERSISTENCE_H
