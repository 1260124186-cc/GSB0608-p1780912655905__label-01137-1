#ifndef STATS_PERSISTENCE_H
#define STATS_PERSISTENCE_H

#include "stats_snapshot.h"
#include "stats_storage.h"
#include <atomic>
#include <thread>
#include <memory>

namespace hcs {

/**
 * 统计数据持久化管理器
 * 负责定时快照和数据清理
 */
class StatsPersistence {
public:
    static StatsPersistence& getInstance();

    ~StatsPersistence();

    StatsPersistence(const StatsPersistence&) = delete;
    StatsPersistence& operator=(const StatsPersistence&) = delete;

    /**
     * 初始化持久化
     */
    bool init(const PersistenceConfig& config);

    /**
     * 启动持久化
     */
    void start();

    /**
     * 停止持久化
     */
    void stop();

    /**
     * 是否运行中
     */
    bool isRunning() const { return running_.load(std::memory_order_acquire); }

    /**
     * 手动保存快照
     */
    bool saveSnapshot();

    /**
     * 查询快照
     */
    std::vector<StatsSnapshot> querySnapshots(
        int64_t startTime,
        int64_t endTime,
        size_t maxPoints = 0);

    /**
     * 手动清理过期数据
     */
    int64_t cleanupExpired();

    /**
     * 获取存储实例
     */
    StatsStorage* getStorage() { return storage_.get(); }

    /**
     * 获取配置
     */
    const PersistenceConfig& getConfig() const { return config_; }

private:
    StatsPersistence();

    void snapshotThreadFunc();
    void cleanupThreadFunc();
    StatsSnapshot createSnapshot();

    PersistenceConfig config_;
    std::unique_ptr<StatsStorage> storage_;

    std::atomic<bool> running_;
    std::thread snapshotThread_;
    std::thread cleanupThread_;
};

} // namespace hcs

#endif // STATS_PERSISTENCE_H
