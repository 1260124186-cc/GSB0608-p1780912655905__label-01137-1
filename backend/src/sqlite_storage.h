#ifndef SQLITE_STORAGE_H
#define SQLITE_STORAGE_H

#include "stats_storage.h"
#include <mutex>
#include <string>

struct sqlite3;
struct sqlite3_stmt;

namespace hcs {

/**
 * SQLite 存储
 */
class SqliteStorage : public StatsStorage {
public:
    SqliteStorage();
    ~SqliteStorage() override;

    bool init(const PersistenceConfig& config) override;
    bool saveSnapshot(const StatsSnapshot& snapshot) override;
    std::vector<StatsSnapshot> querySnapshots(
        int64_t startTime,
        int64_t endTime,
        size_t maxPoints = 0) override;
    int64_t cleanupExpired(int retentionDays) override;
    std::string getName() const override { return "SQLite"; }

private:
    bool ensureDirectory(const std::string& path);
    bool createTable();
    bool prepareStatements();
    void finalizeStatements();

    PersistenceConfig config_;
    mutable std::mutex mutex_;
    sqlite3* db_;
    sqlite3_stmt* insertStmt_;
};

} // namespace hcs

#endif // SQLITE_STORAGE_H
