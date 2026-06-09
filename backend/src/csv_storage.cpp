#include "csv_storage.h"
#include "logger.h"
#include <sstream>
#include <iomanip>
#include <ctime>
#include <filesystem>
#include <algorithm>

namespace hcs {

namespace fs = std::filesystem;

namespace {

bool startsWith(const std::string& str, const std::string& prefix) {
    return str.size() >= prefix.size() &&
           str.compare(0, prefix.size(), prefix) == 0;
}

bool endsWith(const std::string& str, const std::string& suffix) {
    return str.size() >= suffix.size() &&
           str.compare(str.size() - suffix.size(), suffix.size(), suffix) == 0;
}

} // anonymous namespace

CsvStorage::CsvStorage() = default;

CsvStorage::~CsvStorage() {
    if (currentFile_.is_open()) {
        currentFile_.close();
    }
}

bool CsvStorage::init(const PersistenceConfig& config) {
    config_ = config;

    if (!ensureDirectory(config_.dataPath)) {
        LOG_ERROR("Failed to create data directory: " + config_.dataPath);
        return false;
    }

    LOG_INFO("CSV storage initialized, path: " + config_.dataPath);
    return true;
}

bool CsvStorage::ensureDirectory(const std::string& path) {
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

std::string CsvStorage::getDateString(int64_t timestamp) const {
    std::time_t t = static_cast<time_t>(timestamp);
    std::tm tm = *std::localtime(&t);
    std::ostringstream ss;
    ss << std::put_time(&tm, "%Y-%m-%d");
    return ss.str();
}

std::string CsvStorage::getCsvFilePath(int64_t timestamp) const {
    return getCsvFilePathForDate(getDateString(timestamp));
}

std::string CsvStorage::getCsvFilePathForDate(const std::string& dateStr) const {
    return config_.dataPath + "/" + config_.csvFilePrefix + dateStr + ".csv";
}

void CsvStorage::writeHeader(std::ofstream& file) {
    file << "timestamp,timestamp_str,"
         << "current_connections,active_connections,total_connections,bytes_received,bytes_sent,"
         << "total_threads,busy_threads,queue_size,completed_tasks,"
         << "qps,avg_response_ms,success_rate,"
         << "total_requests,success_requests,failed_requests,"
         << "total_memory_blocks,allocated_memory_blocks,free_memory_blocks\n";
}

bool CsvStorage::saveSnapshot(const StatsSnapshot& snapshot) {
    std::lock_guard<std::mutex> lock(mutex_);

    std::string dateStr = getDateString(snapshot.timestamp);

    if (dateStr != currentDate_ || !currentFile_.is_open()) {
        if (currentFile_.is_open()) {
            currentFile_.close();
        }

        currentDate_ = dateStr;
        std::string filePath = getCsvFilePathForDate(dateStr);
        bool fileExists = fs::exists(filePath);

        currentFile_.open(filePath, std::ios::app);
        if (!currentFile_.is_open()) {
            LOG_ERROR("Failed to open CSV file: " + filePath);
            return false;
        }

        if (!fileExists) {
            writeHeader(currentFile_);
        }
    }

    currentFile_ << snapshot.timestamp << ","
                 << "\"" << snapshot.timestampStr << "\","
                 << snapshot.currentConnections << ","
                 << snapshot.activeConnections << ","
                 << snapshot.totalConnections << ","
                 << snapshot.bytesReceived << ","
                 << snapshot.bytesSent << ","
                 << snapshot.totalThreads << ","
                 << snapshot.busyThreads << ","
                 << snapshot.queueSize << ","
                 << snapshot.completedTasks << ","
                 << std::fixed << std::setprecision(6) << snapshot.qps << ","
                 << std::fixed << std::setprecision(6) << snapshot.avgResponseMs << ","
                 << std::fixed << std::setprecision(2) << snapshot.successRate << ","
                 << snapshot.totalRequests << ","
                 << snapshot.successRequests << ","
                 << snapshot.failedRequests << ","
                 << snapshot.totalMemoryBlocks << ","
                 << snapshot.allocatedMemoryBlocks << ","
                 << snapshot.freeMemoryBlocks << "\n";

    currentFile_.flush();
    return true;
}

StatsSnapshot CsvStorage::parseCsvLine(const std::string& line) const {
    StatsSnapshot snapshot;
    std::istringstream ss(line);
    std::string token;
    size_t col = 0;
    bool inQuotes = false;
    std::string currentField;

    for (char c : line) {
        if (c == '"') {
            inQuotes = !inQuotes;
        } else if (c == ',' && !inQuotes) {
            switch (col) {
                case 0: snapshot.timestamp = std::stoll(currentField); break;
                case 1: snapshot.timestampStr = currentField; break;
                case 2: snapshot.currentConnections = std::stoll(currentField); break;
                case 3: snapshot.activeConnections = std::stoll(currentField); break;
                case 4: snapshot.totalConnections = std::stoll(currentField); break;
                case 5: snapshot.bytesReceived = std::stoll(currentField); break;
                case 6: snapshot.bytesSent = std::stoll(currentField); break;
                case 7: snapshot.totalThreads = std::stoi(currentField); break;
                case 8: snapshot.busyThreads = std::stoi(currentField); break;
                case 9: snapshot.queueSize = std::stoi(currentField); break;
                case 10: snapshot.completedTasks = std::stoll(currentField); break;
                case 11: snapshot.qps = std::stod(currentField); break;
                case 12: snapshot.avgResponseMs = std::stod(currentField); break;
                case 13: snapshot.successRate = std::stod(currentField); break;
                case 14: snapshot.totalRequests = std::stoll(currentField); break;
                case 15: snapshot.successRequests = std::stoll(currentField); break;
                case 16: snapshot.failedRequests = std::stoll(currentField); break;
                case 17: snapshot.totalMemoryBlocks = std::stoll(currentField); break;
                case 18: snapshot.allocatedMemoryBlocks = std::stoll(currentField); break;
                case 19: snapshot.freeMemoryBlocks = std::stoll(currentField); break;
            }
            currentField.clear();
            col++;
        } else {
            currentField += c;
        }
    }

    if (!currentField.empty() && col == 19) {
        snapshot.freeMemoryBlocks = std::stoll(currentField);
    }

    return snapshot;
}

std::vector<StatsSnapshot> CsvStorage::querySnapshots(
        int64_t startTime,
        int64_t endTime,
        size_t maxPoints) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<StatsSnapshot> result;

    std::string startDate = getDateString(startTime);
    std::string endDate = getDateString(endTime);

    std::vector<std::string> dateFiles;

    try {
        for (const auto& entry : fs::directory_iterator(config_.dataPath)) {
            if (entry.is_regular_file()) {
                std::string filename = entry.path().filename().string();
                if (startsWith(filename, config_.csvFilePrefix) && endsWith(filename, ".csv")) {
                    std::string dateStr = filename.substr(
                        config_.csvFilePrefix.size(),
                        filename.size() - config_.csvFilePrefix.size() - 4
                    );

                    if (dateStr >= startDate && dateStr <= endDate) {
                        dateFiles.push_back(dateStr);
                    }
                }
            }
        }
    } catch (const fs::filesystem_error& e) {
        LOG_ERROR("Failed to list CSV files: " + std::string(e.what()));
        return result;
    }

    std::sort(dateFiles.begin(), dateFiles.end());

    for (const auto& dateStr : dateFiles) {
        std::string filePath = getCsvFilePathForDate(dateStr);
        std::ifstream file(filePath);

        if (!file.is_open()) {
            LOG_WARN("Failed to open CSV file for reading: " + filePath);
            continue;
        }

        std::string line;
        bool firstLine = true;

        while (std::getline(file, line)) {
            if (firstLine) {
                firstLine = false;
                continue;
            }

            if (line.empty()) continue;

            StatsSnapshot snapshot = parseCsvLine(line);

            if (snapshot.timestamp >= startTime && snapshot.timestamp <= endTime) {
                result.push_back(snapshot);
            }
        }

        file.close();
    }

    if (maxPoints > 0 && result.size() > maxPoints) {
        std::vector<StatsSnapshot> sampled;
        size_t step = result.size() / maxPoints;
        if (step == 0) step = 1;

        for (size_t i = 0; i < result.size(); i += step) {
            sampled.push_back(result[i]);
        }

        if (sampled.back().timestamp != result.back().timestamp) {
            sampled.push_back(result.back());
        }

        result = std::move(sampled);
    }

    return result;
}

int64_t CsvStorage::cleanupExpired(int retentionDays) {
    std::lock_guard<std::mutex> lock(mutex_);
    int64_t deletedCount = 0;

    auto now = std::chrono::system_clock::now();
    auto cutoffTime = now - std::chrono::hours(retentionDays * 24);
    std::time_t cutoffT = std::chrono::system_clock::to_time_t(cutoffTime);
    std::string cutoffDate = getDateString(static_cast<int64_t>(cutoffT));

    try {
        for (const auto& entry : fs::directory_iterator(config_.dataPath)) {
            if (entry.is_regular_file()) {
                std::string filename = entry.path().filename().string();
                if (startsWith(filename, config_.csvFilePrefix) && endsWith(filename, ".csv")) {
                    std::string dateStr = filename.substr(
                        config_.csvFilePrefix.size(),
                        filename.size() - config_.csvFilePrefix.size() - 4
                    );

                    if (dateStr < cutoffDate) {
                        std::string filePath = entry.path().string();

                        std::ifstream file(filePath);
                        if (file.is_open()) {
                            std::string line;
                            int64_t lineCount = 0;
                            while (std::getline(file, line)) {
                                if (!line.empty()) lineCount++;
                            }
                            file.close();
                            if (lineCount > 0) deletedCount += (lineCount - 1);
                        }

                        fs::remove(entry.path());
                        LOG_INFO("Deleted expired CSV file: " + filePath);
                    }
                }
            }
        }
    } catch (const fs::filesystem_error& e) {
        LOG_ERROR("Failed to cleanup expired CSV files: " + std::string(e.what()));
    }

    LOG_INFO("CSV cleanup complete, deleted " + std::to_string(deletedCount) + " records");
    return deletedCount;
}

} // namespace hcs
