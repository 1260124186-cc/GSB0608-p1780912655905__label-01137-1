#include "sqlite_storage.h"
#include "logger.h"
#include <filesystem>
#include <sstream>
#include <iomanip>
#include <ctime>

namespace hcs {

namespace fs = std::filesystem;

#ifdef HCS_USE_SQLITE
#include <sqlite3.h>

SqliteStorage::SqliteStorage()
    : db_(nullptr)
    , insertStmt_(nullptr) {
}

SqliteStorage::~SqliteStorage() {
    std::lock_guard<std::mutex> lock(mutex_);
    finalizeStatements();

    if (db_) {
        sqlite3_close(db_);
        db_ = nullptr;
    }
}

bool SqliteStorage::ensureDirectory(const std::string& path) {
    try {
        if (!fs::exists(path)) {
            return fs::create_directories(path);
        }
        return fs::is_directory(path);
    } catch (const fs::filesystem_error& e) {
        LOG_ERROR("Filesystem error: " + std::string(e.what()));
        return false;
    }
}

bool SqliteStorage::init(const PersistenceConfig& config) {
    config_ = config;

    if (!ensureDirectory(config_.dataPath)) {
        LOG_ERROR("Failed to create data directory: " + config_.dataPath);
        return false;
    }

    std::string dbPath = config_.dataPath + "/" + config_.sqliteDbFile;

    int rc = sqlite3_open(dbPath.c_str(), &db_);
    if (rc != SQLITE_OK) {
        LOG_ERROR("Failed to open SQLite database: " + std::string(sqlite3_errmsg(db_)));
        sqlite3_close(db_);
        db_ = nullptr;
        return false;
    }

    if (!createTable()) {
        return false;
    }

    if (!prepareStatements()) {
        return false;
    }

    LOG_INFO("SQLite storage initialized, database: " + dbPath);
    return true;
}

bool SqliteStorage::createTable() {
    const char* createSql = R"(
        CREATE TABLE IF NOT EXISTS stats_snapshots (
            timestamp INTEGER PRIMARY KEY,
            timestamp_str TEXT NOT NULL,
            current_connections INTEGER,
            active_connections INTEGER,
            total_connections INTEGER,
            bytes_received INTEGER,
            bytes_sent INTEGER,
            total_threads INTEGER,
            busy_threads INTEGER,
            queue_size INTEGER,
            completed_tasks INTEGER,
            qps REAL,
            avg_response_ms REAL,
            success_rate REAL,
            total_requests INTEGER,
            success_requests INTEGER,
            failed_requests INTEGER,
            total_memory_blocks INTEGER,
            allocated_memory_blocks INTEGER,
            free_memory_blocks INTEGER
        );
        CREATE INDEX IF NOT EXISTS idx_timestamp ON stats_snapshots(timestamp);
    )";

    char* errMsg = nullptr;
    int rc = sqlite3_exec(db_, createSql, nullptr, nullptr, &errMsg);

    if (rc != SQLITE_OK) {
        LOG_ERROR("Failed to create table: " + std::string(errMsg));
        sqlite3_free(errMsg);
        return false;
    }

    return true;
}

bool SqliteStorage::prepareStatements() {
    const char* insertSql = R"(
        INSERT OR REPLACE INTO stats_snapshots (
            timestamp, timestamp_str,
            current_connections, active_connections, total_connections,
            bytes_received, bytes_sent,
            total_threads, busy_threads, queue_size, completed_tasks,
            qps, avg_response_ms, success_rate,
            total_requests, success_requests, failed_requests,
            total_memory_blocks, allocated_memory_blocks, free_memory_blocks
        ) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)
    )";

    int rc = sqlite3_prepare_v2(db_, insertSql, -1, &insertStmt_, nullptr);
    if (rc != SQLITE_OK) {
        LOG_ERROR("Failed to prepare insert statement: " + std::string(sqlite3_errmsg(db_)));
        return false;
    }

    return true;
}

void SqliteStorage::finalizeStatements() {
    if (insertStmt_) {
        sqlite3_finalize(insertStmt_);
        insertStmt_ = nullptr;
    }
}

bool SqliteStorage::saveSnapshot(const StatsSnapshot& snapshot) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (!db_ || !insertStmt_) {
        return false;
    }

    sqlite3_reset(insertStmt_);

    int idx = 1;
    sqlite3_bind_int64(insertStmt_, idx++, snapshot.timestamp);
    sqlite3_bind_text(insertStmt_, idx++, snapshot.timestampStr.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(insertStmt_, idx++, snapshot.currentConnections);
    sqlite3_bind_int64(insertStmt_, idx++, snapshot.activeConnections);
    sqlite3_bind_int64(insertStmt_, idx++, snapshot.totalConnections);
    sqlite3_bind_int64(insertStmt_, idx++, snapshot.bytesReceived);
    sqlite3_bind_int64(insertStmt_, idx++, snapshot.bytesSent);
    sqlite3_bind_int(insertStmt_, idx++, snapshot.totalThreads);
    sqlite3_bind_int(insertStmt_, idx++, snapshot.busyThreads);
    sqlite3_bind_int(insertStmt_, idx++, snapshot.queueSize);
    sqlite3_bind_int64(insertStmt_, idx++, snapshot.completedTasks);
    sqlite3_bind_double(insertStmt_, idx++, snapshot.qps);
    sqlite3_bind_double(insertStmt_, idx++, snapshot.avgResponseMs);
    sqlite3_bind_double(insertStmt_, idx++, snapshot.successRate);
    sqlite3_bind_int64(insertStmt_, idx++, snapshot.totalRequests);
    sqlite3_bind_int64(insertStmt_, idx++, snapshot.successRequests);
    sqlite3_bind_int64(insertStmt_, idx++, snapshot.failedRequests);
    sqlite3_bind_int64(insertStmt_, idx++, snapshot.totalMemoryBlocks);
    sqlite3_bind_int64(insertStmt_, idx++, snapshot.allocatedMemoryBlocks);
    sqlite3_bind_int64(insertStmt_, idx++, snapshot.freeMemoryBlocks);

    int rc = sqlite3_step(insertStmt_);
    if (rc != SQLITE_DONE) {
        LOG_ERROR("Failed to insert snapshot: " + std::string(sqlite3_errmsg(db_)));
        return false;
    }

    return true;
}

std::vector<StatsSnapshot> SqliteStorage::querySnapshots(
        int64_t startTime,
        int64_t endTime,
        size_t maxPoints) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<StatsSnapshot> result;

    if (!db_) {
        return result;
    }

    std::ostringstream sql;
    sql << "SELECT timestamp, timestamp_str, "
        << "current_connections, active_connections, total_connections, bytes_received, bytes_sent, "
        << "total_threads, busy_threads, queue_size, completed_tasks, "
        << "qps, avg_response_ms, success_rate, "
        << "total_requests, success_requests, failed_requests, "
        << "total_memory_blocks, allocated_memory_blocks, free_memory_blocks "
        << "FROM stats_snapshots "
        << "WHERE timestamp >= " << startTime << " AND timestamp <= " << endTime << " "
        << "ORDER BY timestamp ASC";

    if (maxPoints > 0) {
        sql << " LIMIT " << maxPoints;
    }

    sqlite3_stmt* stmt = nullptr;
    int rc = sqlite3_prepare_v2(db_, sql.str().c_str(), -1, &stmt, nullptr);
    if (rc != SQLITE_OK) {
        LOG_ERROR("Failed to prepare query statement: " + std::string(sqlite3_errmsg(db_)));
        return result;
    }

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        StatsSnapshot snapshot;
        int col = 0;

        snapshot.timestamp = sqlite3_column_int64(stmt, col++);

        const char* tsStr = reinterpret_cast<const char*>(sqlite3_column_text(stmt, col++));
        if (tsStr) snapshot.timestampStr = tsStr;

        snapshot.currentConnections = sqlite3_column_int64(stmt, col++);
        snapshot.activeConnections = sqlite3_column_int64(stmt, col++);
        snapshot.totalConnections = sqlite3_column_int64(stmt, col++);
        snapshot.bytesReceived = sqlite3_column_int64(stmt, col++);
        snapshot.bytesSent = sqlite3_column_int64(stmt, col++);
        snapshot.totalThreads = sqlite3_column_int(stmt, col++);
        snapshot.busyThreads = sqlite3_column_int(stmt, col++);
        snapshot.queueSize = sqlite3_column_int(stmt, col++);
        snapshot.completedTasks = sqlite3_column_int64(stmt, col++);
        snapshot.qps = sqlite3_column_double(stmt, col++);
        snapshot.avgResponseMs = sqlite3_column_double(stmt, col++);
        snapshot.successRate = sqlite3_column_double(stmt, col++);
        snapshot.totalRequests = sqlite3_column_int64(stmt, col++);
        snapshot.successRequests = sqlite3_column_int64(stmt, col++);
        snapshot.failedRequests = sqlite3_column_int64(stmt, col++);
        snapshot.totalMemoryBlocks = sqlite3_column_int64(stmt, col++);
        snapshot.allocatedMemoryBlocks = sqlite3_column_int64(stmt, col++);
        snapshot.freeMemoryBlocks = sqlite3_column_int64(stmt, col++);

        result.push_back(snapshot);
    }

    sqlite3_finalize(stmt);
    return result;
}

int64_t SqliteStorage::cleanupExpired(int retentionDays) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (!db_) {
        return 0;
    }

    auto now = std::chrono::system_clock::now();
    auto cutoffTime = now - std::chrono::hours(retentionDays * 24);
    std::time_t cutoffT = std::chrono::system_clock::to_time_t(cutoffTime);
    int64_t cutoffTimestamp = static_cast<int64_t>(cutoffT);

    std::ostringstream sql;
    sql << "DELETE FROM stats_snapshots WHERE timestamp < " << cutoffTimestamp;

    char* errMsg = nullptr;
    int rc = sqlite3_exec(db_, sql.str().c_str(), nullptr, nullptr, &errMsg);

    if (rc != SQLITE_OK) {
        LOG_ERROR("Failed to cleanup expired data: " + std::string(errMsg));
        sqlite3_free(errMsg);
        return 0;
    }

    int64_t deletedCount = sqlite3_changes(db_);

    LOG_INFO("SQLite cleanup complete, deleted " + std::to_string(deletedCount) + " records");
    return deletedCount;
}

#else

SqliteStorage::SqliteStorage()
    : db_(nullptr)
    , insertStmt_(nullptr) {
}

SqliteStorage::~SqliteStorage() = default;

bool SqliteStorage::ensureDirectory(const std::string& path) {
    (void)path;
    return false;
}

bool SqliteStorage::init(const PersistenceConfig& config) {
    (void)config;
    LOG_ERROR("SQLite support not compiled in. Please build with -DHCS_USE_SQLITE=ON");
    return false;
}

bool SqliteStorage::createTable() {
    return false;
}

bool SqliteStorage::prepareStatements() {
    return false;
}

void SqliteStorage::finalizeStatements() {
}

bool SqliteStorage::saveSnapshot(const StatsSnapshot& snapshot) {
    (void)snapshot;
    return false;
}

std::vector<StatsSnapshot> SqliteStorage::querySnapshots(
        int64_t startTime,
        int64_t endTime,
        size_t maxPoints) {
    (void)startTime;
    (void)endTime;
    (void)maxPoints;
    return {};
}

int64_t SqliteStorage::cleanupExpired(int retentionDays) {
    (void)retentionDays;
    return 0;
}

#endif

} // namespace hcs
