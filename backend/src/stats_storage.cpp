#include "stats_storage.h"
#include "csv_storage.h"
#include "sqlite_storage.h"
#include "influxdb_storage.h"
#include "logger.h"
#include <memory>

namespace hcs {

std::unique_ptr<StatsStorage> createStorage(StorageBackend backend) {
    switch (backend) {
        case StorageBackend::CSV:
            return std::make_unique<CsvStorage>();

        case StorageBackend::SQLITE:
#ifdef HCS_USE_SQLITE
            return std::make_unique<SqliteStorage>();
#else
            LOG_WARN("SQLite support not compiled in, falling back to CSV storage");
            return std::make_unique<CsvStorage>();
#endif

        case StorageBackend::INFLUXDB:
            return std::make_unique<InfluxdbStorage>();

        default:
            LOG_ERROR("Unknown storage backend, falling back to CSV storage");
            return std::make_unique<CsvStorage>();
    }
}

} // namespace hcs
