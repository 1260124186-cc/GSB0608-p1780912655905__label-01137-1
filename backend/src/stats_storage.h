#ifndef STATS_STORAGE_H
#define STATS_STORAGE_H

#include "stats_snapshot.h"
#include <vector>
#include <memory>
#include <string>

namespace hcs {

/**
 * 统计数据存储抽象基类
 */
class StatsStorage {
public:
    virtual ~StatsStorage() = default;

    /**
     * 初始化存储
     */
    virtual bool init(const PersistenceConfig& config) = 0;

    /**
     * 保存快照
     */
    virtual bool saveSnapshot(const StatsSnapshot& snapshot) = 0;

    /**
     * 查询时间范围内的快照
     * @param startTime 开始时间戳(秒)
     * @param endTime 结束时间戳(秒)
     * @param maxPoints 最大返回点数(0表示不限制)
     */
    virtual std::vector<StatsSnapshot> querySnapshots(
        int64_t startTime,
        int64_t endTime,
        size_t maxPoints = 0) = 0;

    /**
     * 清理过期数据
     * @param retentionDays 保留天数
     * @return 清理的数据条数
     */
    virtual int64_t cleanupExpired(int retentionDays) = 0;

    /**
     * 获取存储名称
     */
    virtual std::string getName() const = 0;
};

/**
 * 创建存储实例
 */
std::unique_ptr<StatsStorage> createStorage(StorageBackend backend);

} // namespace hcs

#endif // STATS_STORAGE_H
