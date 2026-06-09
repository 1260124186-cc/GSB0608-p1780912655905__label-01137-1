#include <iostream>
#include <csignal>
#include <cstdlib>
#include <string>
#include <cstring>
#include "server.h"
#include "logger.h"
#include "stats_snapshot.h"

using namespace hcs;

// 全局服务器指针，用于信号处理
static Server* g_server = nullptr;

void signalHandler(int signum) {
    std::cout << "\nReceived signal " << signum << ", shutting down..." << std::endl;

    if (g_server) {
        g_server->stop();
    }
}

void setupSignalHandlers() {
    signal(SIGINT, signalHandler);
    signal(SIGTERM, signalHandler);
    signal(SIGPIPE, SIG_IGN);  // 忽略 SIGPIPE
}

void printBanner() {
    std::cout << R"(
    ╦ ╦╔═╗╔═╗  ╔═╗┌─┐┬─┐┬  ┬┌─┐┬─┐
    ╠═╣║  ╚═╗  ╚═╗├┤ ├┬┘└┐┌┘├┤ ├┬┘
    ╩ ╩╚═╝╚═╝  ╚═╝└─┘┴└─ └┘ └─┘┴└─
    High Concurrency Server v1.0
    )" << std::endl;
}

const char* getEnv(const char* name, const char* defaultValue) {
    const char* val = std::getenv(name);
    return val ? val : defaultValue;
}

void loadConfigFromEnv(ServerConfig& config) {
    // 服务器配置
    const char* port = getEnv("HCS_PORT", "8080");
    config.port = static_cast<uint16_t>(std::atoi(port));

    const char* host = getEnv("HCS_HOST", "0.0.0.0");
    config.host = host;

    const char* threads = getEnv("HCS_THREADS", "0");
    config.threadPoolSize = std::atoi(threads);

    // 持久化配置
    const char* persistence = getEnv("HCS_ENABLE_PERSISTENCE", "true");
    if (std::strcmp(persistence, "false") == 0 || std::strcmp(persistence, "0") == 0) {
        config.enablePersistence = false;
    }

    const char* backend = getEnv("HCS_STORAGE_BACKEND", "csv");
    config.persistenceConfig.backend = stringToStorageBackend(backend);

    const char* retentionDays = getEnv("HCS_RETENTION_DAYS", "7");
    config.persistenceConfig.retentionDays = std::atoi(retentionDays);

    const char* snapshotInterval = getEnv("HCS_SNAPSHOT_INTERVAL", "60");
    config.persistenceConfig.snapshotIntervalSec = std::atoi(snapshotInterval);

    const char* dataPath = getEnv("HCS_DATA_PATH", "data/stats");
    config.persistenceConfig.dataPath = dataPath;

    // InfluxDB 配置
    const char* influxUrl = getEnv("HCS_INFLUX_URL", "http://localhost:8086");
    config.persistenceConfig.influxUrl = influxUrl;

    const char* influxToken = getEnv("HCS_INFLUX_TOKEN", "");
    config.persistenceConfig.influxToken = influxToken;

    const char* influxOrg = getEnv("HCS_INFLUX_ORG", "hcs");
    config.persistenceConfig.influxOrg = influxOrg;

    const char* influxBucket = getEnv("HCS_INFLUX_BUCKET", "stats");
    config.persistenceConfig.influxBucket = influxBucket;
}

int main(int argc, char* argv[]) {
    printBanner();

    // 先从环境变量加载配置
    ServerConfig config;
    loadConfigFromEnv(config);

    // 解析命令行参数（命令行参数优先级高于环境变量）
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];

        if (arg == "-p" || arg == "--port") {
            if (i + 1 < argc) {
                config.port = static_cast<uint16_t>(std::atoi(argv[++i]));
            }
        } else if (arg == "-h" || arg == "--host") {
            if (i + 1 < argc) {
                config.host = argv[++i];
            }
        } else if (arg == "-t" || arg == "--threads") {
            if (i + 1 < argc) {
                config.threadPoolSize = std::atoi(argv[++i]);
            }
        } else if (arg == "--storage-backend" || arg == "-s") {
            if (i + 1 < argc) {
                std::string backendStr = argv[++i];
                config.persistenceConfig.backend = stringToStorageBackend(backendStr);
            }
        } else if (arg == "--retention-days" || arg == "-r") {
            if (i + 1 < argc) {
                config.persistenceConfig.retentionDays = std::atoi(argv[++i]);
            }
        } else if (arg == "--snapshot-interval" || arg == "-i") {
            if (i + 1 < argc) {
                config.persistenceConfig.snapshotIntervalSec = std::atoi(argv[++i]);
            }
        } else if (arg == "--data-path" || arg == "-d") {
            if (i + 1 < argc) {
                config.persistenceConfig.dataPath = argv[++i];
            }
        } else if (arg == "--no-persistence") {
            config.enablePersistence = false;
        } else if (arg == "--help") {
            std::cout << "Usage: " << argv[0] << " [options]\n"
                      << "Options:\n"
                      << "  -p, --port <port>              Server port (default: 8080)\n"
                      << "  -h, --host <host>              Server host (default: 0.0.0.0)\n"
                      << "  -t, --threads <num>            Thread pool size (default: auto)\n"
                      << "  -s, --storage-backend <type>   Storage backend: csv, sqlite, influxdb (default: csv)\n"
                      << "  -r, --retention-days <days>    Data retention days (default: 7)\n"
                      << "  -i, --snapshot-interval <sec>  Snapshot interval in seconds (default: 60)\n"
                      << "  -d, --data-path <path>         Data storage path (default: data/stats)\n"
                      << "  --no-persistence               Disable stats persistence\n"
                      << "  --help                         Show this help message\n";
            return 0;
        }
    }

    // 设置日志级别
    Logger::getInstance().setLevel(LogLevel::INFO);

    // 设置信号处理
    setupSignalHandlers();

    // 创建服务器
    Server server(config);
    g_server = &server;

    // 初始化
    if (!server.init()) {
        LOG_FATAL("Failed to initialize server");
        return 1;
    }

    // 启动服务器
    server.start();

    return 0;
}
