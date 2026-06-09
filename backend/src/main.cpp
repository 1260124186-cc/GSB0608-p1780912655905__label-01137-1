#include <iostream>
#include <csignal>
#include <cstdlib>
#include <string>
#include "server.h"
#include "history_recorder.h"
#include "logger.h"

using namespace hcs;

// 全局服务器指针，用于信号处理
static Server* g_server = nullptr;

void signalHandler(int signum) {
    std::cout << "\nReceived signal " << signum << ", shutting down..." << std::endl;

    // 停止历史采集
    HistoryRecorder::getInstance().stop();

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

int main(int argc, char* argv[]) {
    printBanner();

    // 解析命令行参数
    ServerConfig config;
    HistoryConfig historyCfg;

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
        } else if (arg == "--history-backend") {
            if (i + 1 < argc) {
                historyCfg.backend = HistoryRecorder::parseBackend(argv[++i]);
            }
        } else if (arg == "--history-interval") {
            if (i + 1 < argc) {
                historyCfg.interval_seconds = std::atoi(argv[++i]);
            }
        } else if (arg == "--history-retention-days") {
            if (i + 1 < argc) {
                historyCfg.retention_days = std::atoi(argv[++i]);
            }
        } else if (arg == "--history-csv-path") {
            if (i + 1 < argc) historyCfg.csv_path = argv[++i];
        } else if (arg == "--history-sqlite-path") {
            if (i + 1 < argc) historyCfg.sqlite_path = argv[++i];
        } else if (arg == "--history-influx-url") {
            if (i + 1 < argc) historyCfg.influx_url = argv[++i];
        } else if (arg == "--history-influx-token") {
            if (i + 1 < argc) historyCfg.influx_token = argv[++i];
        } else if (arg == "--history-influx-org") {
            if (i + 1 < argc) historyCfg.influx_org = argv[++i];
        } else if (arg == "--history-influx-bucket") {
            if (i + 1 < argc) historyCfg.influx_bucket = argv[++i];
        } else if (arg == "--history-disabled") {
            historyCfg.enabled = false;
        } else if (arg == "--help") {
            std::cout << "Usage: " << argv[0] << " [options]\n"
                      << "Options:\n"
                      << "  -p, --port <port>             Server port (default: 8080)\n"
                      << "  -h, --host <host>             Server host (default: 0.0.0.0)\n"
                      << "  -t, --threads <num>           Thread pool size (default: auto)\n"
                      << "\nHistory persistence options:\n"
                      << "  --history-backend <csv|sqlite|influxdb>  (default: csv)\n"
                      << "  --history-interval <sec>      Snapshot interval (default: 60)\n"
                      << "  --history-retention-days <n>  Retention period (default: 7)\n"
                      << "  --history-csv-path <path>     CSV file path\n"
                      << "  --history-sqlite-path <path>  SQLite db path\n"
                      << "  --history-influx-url <url>    InfluxDB v2 url\n"
                      << "  --history-influx-token <tok>  InfluxDB auth token\n"
                      << "  --history-influx-org <org>    InfluxDB organization\n"
                      << "  --history-influx-bucket <b>   InfluxDB bucket\n"
                      << "  --history-disabled            Disable history persistence\n"
                      << "  --help                        Show this help message\n";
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

    // 启动历史数据采集器（在 server.init() 之后，确保 StatsCollector 已就绪）
    HistoryRecorder::getInstance().start(historyCfg);

    // 启动服务器
    server.start();

    // 服务器停止后停止历史采集
    HistoryRecorder::getInstance().stop();

    return 0;
}
