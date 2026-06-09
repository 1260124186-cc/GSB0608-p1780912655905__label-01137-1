#ifndef CSV_STORAGE_H
#define CSV_STORAGE_H

#include "stats_storage.h"
#include <fstream>
#include <mutex>
#include <string>

namespace hcs {

/**
 * CSV 文件存储
 * 按天分割文件
 */
class CsvStorage : public StatsStorage {
public:
    CsvStorage();
    ~CsvStorage() override;

    bool init(const PersistenceConfig& config) override;
    bool saveSnapshot(const StatsSnapshot& snapshot) override;
    std::vector<StatsSnapshot> querySnapshots(
        int64_t startTime,
        int64_t endTime,
        size_t maxPoints = 0) override;
    int64_t cleanupExpired(int retentionDays) override;
    std::string getName() const override { return "CSV"; }

private:
    std::string getCsvFilePath(int64_t timestamp) const;
    std::string getCsvFilePathForDate(const std::string& dateStr) const;
    bool ensureDirectory(const std::string& path);
    void writeHeader(std::ofstream& file);
    std::string getDateString(int64_t timestamp) const;
    StatsSnapshot parseCsvLine(const std::string& line) const;

    PersistenceConfig config_;
    mutable std::mutex mutex_;
    std::string currentDate_;
    std::ofstream currentFile_;
};

} // namespace hcs

#endif // CSV_STORAGE_H
