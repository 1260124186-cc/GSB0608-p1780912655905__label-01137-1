#include "stats_persistence.h"
#include "stats_collector.h"
#include "logger.h"
#include <chrono>
#include <sstream>
#include <iomanip>
#include <ctime>

namespace hcs {

StatsPersistence& StatsPersistence::getInstance() {
    static StatsPersistence instance;
    return instance;
}

StatsPersistence::StatsPersistence()
    : running_(false) {
}

StatsPersistence::~StatsPersistence() {
    stop();
}

bool StatsPersistence::init(const PersistenceConfig& config) {
    config_ = config;

    storage_ = createStorage(config.backend);
    if (!storage_) {
        LOG_ERROR("Failed to create storage");
        return false;
    }

    if (!storage_->init(config)) {
        LOG_ERROR("Failed to initialize storage");
        return false;
    }

    LOG_INFO("StatsPersistence initialized with " + storage_->getName() + " backend");
    return true;
}

void StatsPersistence::start() {
    if (running_.load()) {
        return;
    }

    running_.store(true, std::memory_order_release);
    snapshotThread_ = std::thread(&StatsPersistence::snapshotThreadFunc, this);
    cleanupThread_ = std::thread(&StatsPersistence::cleanupThreadFunc, this);

    LOG_INFO("StatsPersistence started");
}

void StatsPersistence::stop() {
    if (!running_.load()) {
        return;
    }

    running_.store(false, std::memory_order_release);

    if (snapshotThread_.joinable()) {
        snapshotThread_.join();
    }

    if (cleanupThread_.joinable()) {
        cleanupThread_.join();
    }

    LOG_INFO("StatsPersistence stopped");
}

StatsSnapshot StatsPersistence::createSnapshot() {
    StatsSnapshot snapshot;

    auto now = std::chrono::system_clock::now();
    std::time_t nowT = std::chrono::system_clock::to_time_t(now);
    snapshot.timestamp = static_cast<int64_t>(nowT);

    std::tm tm = *std::localtime(&nowT);
    std::ostringstream ss;
    ss << std::put_time(&tm, "%Y-%m-%d %H:%M:%S");
    snapshot.timestampStr = ss.str();

    auto stats = StatsCollector::getInstance().getStats();

    snapshot.currentConnections = stats.connections.currentConnections;
    snapshot.activeConnections = stats.connections.activeConnections;
    snapshot.totalConnections = stats.connections.totalConnections;
    snapshot.bytesReceived = stats.connections.bytesReceived;
    snapshot.bytesSent = stats.connections.bytesSent;

    snapshot.totalThreads = stats.threadPool.totalThreads;
    snapshot.busyThreads = stats.threadPool.busyThreads;
    snapshot.queueSize = stats.threadPool.queueSize;
    snapshot.completedTasks = stats.threadPool.completedTasks;

    snapshot.qps = stats.qps;
    snapshot.avgResponseMs = stats.avgResponseMs;
    snapshot.successRate = stats.successRate;

    snapshot.totalRequests = stats.totalRequests;
    snapshot.successRequests = stats.successRequests;
    snapshot.failedRequests = stats.failedRequests;

    int64_t totalBlocks = 0;
    int64_t allocatedBlocks = 0;
    int64_t freeBlocks = 0;

    for (const auto& pool : stats.memoryPools) {
        totalBlocks += pool.totalBlocks;
        allocatedBlocks += pool.allocatedBlocks;
        freeBlocks += pool.freeBlocks;
    }

    snapshot.totalMemoryBlocks = totalBlocks;
    snapshot.allocatedMemoryBlocks = allocatedBlocks;
    snapshot.freeMemoryBlocks = freeBlocks;

    return snapshot;
}

bool StatsPersistence::saveSnapshot() {
    if (!storage_) {
        return false;
    }

    StatsSnapshot snapshot = createSnapshot();
    return storage_->saveSnapshot(snapshot);
}

void StatsPersistence::snapshotThreadFunc() {
    LOG_INFO("Snapshot thread started, interval: " + std::to_string(config_.snapshotIntervalSec) + "s");

    while (running_.load()) {
        try {
            saveSnapshot();
        } catch (const std::exception& e) {
            LOG_ERROR("Failed to save snapshot: " + std::string(e.what()));
        }

        for (int i = 0; i < config_.snapshotIntervalSec && running_.load(); ++i) {
            std::this_thread::sleep_for(std::chrono::seconds(1));
        }
    }

    LOG_INFO("Snapshot thread stopped");
}

void StatsPersistence::cleanupThreadFunc() {
    LOG_INFO("Cleanup thread started, retention: " + std::to_string(config_.retentionDays) + " days");

    while (running_.load()) {
        try {
            cleanupExpired();
        } catch (const std::exception& e) {
            LOG_ERROR("Failed to cleanup expired data: " + std::string(e.what()));
        }

        for (int i = 0; i < 3600 && running_.load(); ++i) {
            std::this_thread::sleep_for(std::chrono::seconds(1));
        }
    }

    LOG_INFO("Cleanup thread stopped");
}

std::vector<StatsSnapshot> StatsPersistence::querySnapshots(
        int64_t startTime,
        int64_t endTime,
        size_t maxPoints) {
    if (!storage_) {
        return {};
    }

    return storage_->querySnapshots(startTime, endTime, maxPoints);
}

int64_t StatsPersistence::cleanupExpired() {
    if (!storage_) {
        return 0;
    }

    return storage_->cleanupExpired(config_.retentionDays);
}

} // namespace hcs
