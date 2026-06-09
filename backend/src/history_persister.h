#ifndef HISTORY_PERSISTER_H
#define HISTORY_PERSISTER_H

#include <string>
#include <vector>
#include <memory>
#include <mutex>
#include <chrono>
#include <fstream>
#include <functional>
#include <thread>
#include <atomic>
#include <sstream>
#include <iomanip>
#include <algorithm>
#include <cstring>
#include <cstdlib>

// Conditional includes
#ifdef HAVE_SQLITE3
#include <sqlite3.h>
#endif

#ifdef HAVE_CURL
#include <curl/curl.h>
#endif

#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>

namespace hcs {

struct HistoryPoint {
    int64_t timestamp;
    double qps;
    int64_t connections;
    int64_t queueSize;
    int64_t activeThreads;
    double avgResponseMs;
    double successRate;
    int64_t totalRequests;
    int64_t memoryUsed;
};

struct HistoryQueryResult {
    std::vector<HistoryPoint> points;
    int64_t startTime;
    int64_t endTime;
    size_t pointCount;
};

enum class StorageBackend {
    CSV,
    SQLITE,
    INFLUXDB,
    NONE
};

struct PersisterConfig {
    StorageBackend backend = StorageBackend::SQLITE;
    std::string dataDir = "./data";
    std::string csvFilename = "stats_history.csv";
    std::string sqliteDbPath = "./data/stats.db";
    std::string influxUrl = "http://localhost:8086";
    std::string influxToken = "";
    std::string influxOrg = "hcs";
    std::string influxBucket = "server_stats";
    int retentionDays = 7;
    int snapshotIntervalSeconds = 60;
};

class HistoryStorage {
public:
    virtual ~HistoryStorage() = default;
    virtual bool init(const PersisterConfig& config) = 0;
    virtual bool writePoint(const HistoryPoint& point) = 0;
    virtual HistoryQueryResult queryRange(int64_t startTime, int64_t endTime) = 0;
    virtual bool cleanupOldData(int retentionDays) = 0;
    virtual void shutdown() = 0;
};

class CsvStorage : public HistoryStorage {
public:
    CsvStorage() = default;
    ~CsvStorage() override;

    bool init(const PersisterConfig& config) override;
    bool writePoint(const HistoryPoint& point) override;
    HistoryQueryResult queryRange(int64_t startTime, int64_t endTime) override;
    bool cleanupOldData(int retentionDays) override;
    void shutdown() override;

private:
    std::string filePath_;
    std::ofstream fileStream_;
    std::mutex writeMutex_;
    bool initialized_ = false;

    bool writeHeader();
    HistoryPoint parseLine(const std::string& line);
    std::string formatPoint(const HistoryPoint& point);
};

#ifdef HAVE_SQLITE3
class SqliteStorage : public HistoryStorage {
public:
    SqliteStorage() = default;
    ~SqliteStorage() override;

    bool init(const PersisterConfig& config) override;
    bool writePoint(const HistoryPoint& point) override;
    HistoryQueryResult queryRange(int64_t startTime, int64_t endTime) override;
    bool cleanupOldData(int retentionDays) override;
    void shutdown() override;

private:
    std::string dbPath_;
    sqlite3* db_ = nullptr;
    std::mutex writeMutex_;
    bool initialized_ = false;
    sqlite3_stmt* insertStmt_ = nullptr;

    bool createTable();
    bool prepareStatements();
};
#endif

class InfluxdbStorage : public HistoryStorage {
public:
    InfluxdbStorage() = default;
    ~InfluxdbStorage() override;

    bool init(const PersisterConfig& config) override;
    bool writePoint(const HistoryPoint& point) override;
    HistoryQueryResult queryRange(int64_t startTime, int64_t endTime) override;
    bool cleanupOldData(int retentionDays) override;
    void shutdown() override;

private:
    PersisterConfig config_;
    std::mutex writeMutex_;
    bool initialized_ = false;
#ifdef HAVE_CURL
    CURL* curl_ = nullptr;
#else
    int sockFd_ = -1;
    std::string host_;
    int port_ = 8086;
#endif

    std::string buildLineProtocol(const HistoryPoint& point);
    std::string buildFluxQuery(int64_t startTime, int64_t endTime);
    bool writeData(const std::string& body);
    std::string queryData(const std::string& fluxQuery);
    HistoryQueryResult parseQueryResponse(const std::string& response, int64_t startTime, int64_t endTime);
#ifndef HAVE_CURL
    void parseUrl(const std::string& url);
    std::string httpRequest(const std::string& method, const std::string& path, const std::string& body);
#endif
};

class HistoryPersister {
public:
    static HistoryPersister& getInstance();

    HistoryPersister(const HistoryPersister&) = delete;
    HistoryPersister& operator=(const HistoryPersister&) = delete;

    void init(const PersisterConfig& config = PersisterConfig());
    void start();
    void stop();
    void flush();

    HistoryQueryResult queryHistory(int64_t startTime, int64_t endTime);

    void onSnapshotTaken(std::function<void(const HistoryPoint&)> callback);

    bool isEnabled() const { return storage_ != nullptr; }
    const PersisterConfig& getConfig() const { return config_; }

private:
    HistoryPersister();
    ~HistoryPersister() = default;

    void snapshotLoop();
    HistoryPoint collectCurrentStats();
    void performCleanupIfNeeded();

    std::unique_ptr<HistoryStorage> createStorage(StorageBackend backend);

    PersisterConfig config_;
    std::unique_ptr<HistoryStorage> storage_;
    std::atomic<bool> running_{false};
    std::thread snapshotThread_;
    std::mutex mutex_;
    std::chrono::system_clock::time_point lastCleanup_;
    std::function<void(const HistoryPoint&)> snapshotCallback_;
};

void registerHistoryRoutes(HttpHandler& handler);

} // namespace hcs

#endif // HISTORY_PERSISTER_H
