#include "history_recorder.h"
#include "stats_collector.h"
#include "logger.h"

#include <algorithm>
#include <sstream>
#include <iomanip>
#include <ctime>
#include <cstring>
#include <cstdio>
#include <sys/stat.h>
#include <sys/types.h>

#ifdef HCS_HAVE_SQLITE3
#include <sqlite3.h>
#endif

#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <unistd.h>

namespace hcs {

// ==================== 单例 ====================

HistoryRecorder& HistoryRecorder::getInstance() {
    static HistoryRecorder instance;
    return instance;
}

HistoryRecorder::~HistoryRecorder() {
    stop();
}

// ==================== Backend 解析 ====================

HistoryBackend HistoryRecorder::parseBackend(const std::string& s) {
    std::string lower;
    lower.reserve(s.size());
    for (char c : s) lower.push_back(static_cast<char>(::tolower(c)));
    if (lower == "sqlite" || lower == "sqlite3") return HistoryBackend::SQLITE;
    if (lower == "influx" || lower == "influxdb") return HistoryBackend::INFLUXDB;
    return HistoryBackend::CSV;
}

std::string HistoryRecorder::backendToString(HistoryBackend b) {
    switch (b) {
        case HistoryBackend::SQLITE: return "sqlite";
        case HistoryBackend::INFLUXDB: return "influxdb";
        default: return "csv";
    }
}

// ==================== 启动 / 停止 ====================

bool HistoryRecorder::start(const HistoryConfig& config) {
    if (running_.load(std::memory_order_acquire)) {
        LOG_WARN("HistoryRecorder already running");
        return true;
    }

    config_ = config;
    if (!config_.enabled) {
        LOG_INFO("HistoryRecorder disabled by configuration");
        return true;
    }

    if (config_.interval_seconds < 1) config_.interval_seconds = 60;
    if (config_.retention_days < 1) config_.retention_days = 7;

    // 准备文件目录
    if (config_.backend == HistoryBackend::CSV) {
        ensureParentDir(config_.csv_path);
        // CSV 写入表头（若文件不存在）
        std::lock_guard<std::mutex> lock(fileMutex_);
        std::ifstream check(config_.csv_path);
        bool fileExists = check.good();
        check.close();
        if (!fileExists) {
            std::ofstream ofs(config_.csv_path, std::ios::out | std::ios::app);
            if (ofs.is_open()) {
                ofs << "timestamp,qps,connections,active_connections,queue_size,"
                       "busy_threads,avg_response_ms,success_rate,total_requests,"
                       "bytes_received,bytes_sent\n";
            } else {
                LOG_ERROR("Cannot open CSV file: " + config_.csv_path);
            }
        }
    } else if (config_.backend == HistoryBackend::SQLITE) {
        ensureParentDir(config_.sqlite_path);
#ifdef HCS_HAVE_SQLITE3
        sqlite3* db = nullptr;
        if (sqlite3_open(config_.sqlite_path.c_str(), &db) == SQLITE_OK) {
            const char* sql =
                "CREATE TABLE IF NOT EXISTS history ("
                "timestamp INTEGER PRIMARY KEY,"
                "qps REAL, connections INTEGER, active_connections INTEGER,"
                "queue_size INTEGER, busy_threads INTEGER,"
                "avg_response_ms REAL, success_rate REAL,"
                "total_requests INTEGER, bytes_received INTEGER, bytes_sent INTEGER"
                ");";
            char* err = nullptr;
            if (sqlite3_exec(db, sql, nullptr, nullptr, &err) != SQLITE_OK) {
                LOG_ERROR(std::string("SQLite init failed: ") + (err ? err : ""));
                if (err) sqlite3_free(err);
            }
            sqlite3_close(db);
        } else {
            LOG_ERROR("Failed to open SQLite database: " + config_.sqlite_path);
        }
#else
        LOG_WARN("SQLite backend requested but binary built without SQLite3 support; "
                 "falling back to CSV");
        config_.backend = HistoryBackend::CSV;
        ensureParentDir(config_.csv_path);
#endif
    }

    running_.store(true, std::memory_order_release);
    worker_ = std::thread(&HistoryRecorder::workerLoop, this);

    LOG_INFO("HistoryRecorder started (backend=" + backendToString(config_.backend) +
             ", interval=" + std::to_string(config_.interval_seconds) + "s" +
             ", retention=" + std::to_string(config_.retention_days) + "d)");
    return true;
}

void HistoryRecorder::stop() {
    if (!running_.exchange(false)) {
        return;
    }
    cv_.notify_all();
    if (worker_.joinable()) {
        worker_.join();
    }
    LOG_INFO("HistoryRecorder stopped");
}

// ==================== 后台线程 ====================

void HistoryRecorder::workerLoop() {
    while (running_.load(std::memory_order_acquire)) {
        try {
            auto snap = captureSnapshot();
            writeSnapshot(snap);

            // 每小时执行一次保留策略
            auto now = std::chrono::system_clock::now().time_since_epoch();
            int64_t nowSec = std::chrono::duration_cast<std::chrono::seconds>(now).count();
            if (nowSec - lastRetentionTs_ >= 3600) {
                enforceRetention();
                lastRetentionTs_ = nowSec;
            }
        } catch (const std::exception& e) {
            LOG_ERROR(std::string("HistoryRecorder loop error: ") + e.what());
        }

        // 等待下一次采集
        std::unique_lock<std::mutex> lk(cvMutex_);
        cv_.wait_for(lk, std::chrono::seconds(config_.interval_seconds),
                     [this]() { return !running_.load(std::memory_order_acquire); });
    }
}

HistorySnapshot HistoryRecorder::captureSnapshot() {
    HistorySnapshot snap{};
    auto stats = StatsCollector::getInstance().getStats();

    auto now = std::chrono::system_clock::now().time_since_epoch();
    snap.timestamp = std::chrono::duration_cast<std::chrono::seconds>(now).count();
    snap.qps = stats.qps;
    snap.connections = static_cast<int64_t>(stats.connections.currentConnections);
    snap.active_connections = static_cast<int64_t>(stats.connections.activeConnections);
    snap.queue_size = static_cast<int64_t>(stats.threadPool.queueSize);
    snap.busy_threads = static_cast<int64_t>(stats.threadPool.busyThreads);
    snap.avg_response_ms = stats.avgResponseMs;
    snap.success_rate = stats.successRate;
    snap.total_requests = stats.totalRequests;
    snap.bytes_received = static_cast<int64_t>(stats.connections.bytesReceived);
    snap.bytes_sent = static_cast<int64_t>(stats.connections.bytesSent);
    return snap;
}

void HistoryRecorder::writeSnapshot(const HistorySnapshot& snap) {
    switch (config_.backend) {
        case HistoryBackend::CSV: writeCsv(snap); break;
        case HistoryBackend::SQLITE: writeSqlite(snap); break;
        case HistoryBackend::INFLUXDB: writeInflux(snap); break;
    }
}

// ==================== CSV 写入 ====================

void HistoryRecorder::writeCsv(const HistorySnapshot& snap) {
    std::lock_guard<std::mutex> lock(fileMutex_);
    std::ofstream ofs(config_.csv_path, std::ios::out | std::ios::app);
    if (!ofs.is_open()) {
        LOG_ERROR("Cannot open CSV file for writing: " + config_.csv_path);
        return;
    }
    ofs << snap.timestamp << ","
        << std::fixed << std::setprecision(2) << snap.qps << ","
        << snap.connections << ","
        << snap.active_connections << ","
        << snap.queue_size << ","
        << snap.busy_threads << ","
        << std::fixed << std::setprecision(2) << snap.avg_response_ms << ","
        << std::fixed << std::setprecision(2) << snap.success_rate << ","
        << snap.total_requests << ","
        << snap.bytes_received << ","
        << snap.bytes_sent << "\n";
}

// ==================== SQLite 写入 ====================

void HistoryRecorder::writeSqlite(const HistorySnapshot& snap) {
#ifdef HCS_HAVE_SQLITE3
    std::lock_guard<std::mutex> lock(fileMutex_);
    sqlite3* db = nullptr;
    if (sqlite3_open(config_.sqlite_path.c_str(), &db) != SQLITE_OK) {
        LOG_ERROR("SQLite open failed for writing");
        if (db) sqlite3_close(db);
        return;
    }

    const char* sql =
        "INSERT OR REPLACE INTO history "
        "(timestamp,qps,connections,active_connections,queue_size,busy_threads,"
        "avg_response_ms,success_rate,total_requests,bytes_received,bytes_sent) "
        "VALUES (?,?,?,?,?,?,?,?,?,?,?);";

    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_int64(stmt, 1, snap.timestamp);
        sqlite3_bind_double(stmt, 2, snap.qps);
        sqlite3_bind_int64(stmt, 3, snap.connections);
        sqlite3_bind_int64(stmt, 4, snap.active_connections);
        sqlite3_bind_int64(stmt, 5, snap.queue_size);
        sqlite3_bind_int64(stmt, 6, snap.busy_threads);
        sqlite3_bind_double(stmt, 7, snap.avg_response_ms);
        sqlite3_bind_double(stmt, 8, snap.success_rate);
        sqlite3_bind_int64(stmt, 9, snap.total_requests);
        sqlite3_bind_int64(stmt, 10, snap.bytes_received);
        sqlite3_bind_int64(stmt, 11, snap.bytes_sent);
        if (sqlite3_step(stmt) != SQLITE_DONE) {
            LOG_ERROR(std::string("SQLite insert failed: ") + sqlite3_errmsg(db));
        }
        sqlite3_finalize(stmt);
    }
    sqlite3_close(db);
#else
    (void)snap;
    LOG_WARN("SQLite backend used but support not compiled in");
#endif
}

// ==================== InfluxDB 写入 ====================

namespace {

// 简易 HTTP POST，不依赖 libcurl
bool simpleHttpPost(const std::string& url,
                    const std::string& body,
                    const std::vector<std::string>& extraHeaders,
                    std::string* responseOut = nullptr,
                    const std::string& contentType = "text/plain; charset=utf-8") {
    // 解析 url -> protocol/host/port/path（仅支持 http://）
    std::string protocol, host, path;
    int port = 80;

    size_t protoEnd = url.find("://");
    if (protoEnd == std::string::npos) return false;
    protocol = url.substr(0, protoEnd);
    if (protocol != "http") {
        LOG_ERROR("Only http:// supported for InfluxDB write");
        return false;
    }

    size_t hostStart = protoEnd + 3;
    size_t pathStart = url.find('/', hostStart);
    std::string hostPort;
    if (pathStart == std::string::npos) {
        hostPort = url.substr(hostStart);
        path = "/";
    } else {
        hostPort = url.substr(hostStart, pathStart - hostStart);
        path = url.substr(pathStart);
    }
    size_t colon = hostPort.find(':');
    if (colon != std::string::npos) {
        host = hostPort.substr(0, colon);
        port = std::atoi(hostPort.substr(colon + 1).c_str());
    } else {
        host = hostPort;
    }

    struct addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    struct addrinfo* res = nullptr;
    std::string portStr = std::to_string(port);
    if (getaddrinfo(host.c_str(), portStr.c_str(), &hints, &res) != 0 || !res) {
        return false;
    }

    int sockfd = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
    if (sockfd < 0) {
        freeaddrinfo(res);
        return false;
    }

    // 设置超时
    struct timeval tv{};
    tv.tv_sec = 5;
    tv.tv_usec = 0;
    setsockopt(sockfd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    setsockopt(sockfd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

    if (connect(sockfd, res->ai_addr, res->ai_addrlen) < 0) {
        ::close(sockfd);
        freeaddrinfo(res);
        return false;
    }
    freeaddrinfo(res);

    std::ostringstream req;
    req << "POST " << path << " HTTP/1.1\r\n"
        << "Host: " << host << ":" << port << "\r\n"
        << "Content-Length: " << body.size() << "\r\n"
        << "Content-Type: " << contentType << "\r\n"
        << "Accept: application/csv\r\n";
    for (const auto& h : extraHeaders) {
        req << h << "\r\n";
    }
    req << "Connection: close\r\n\r\n"
        << body;

    std::string reqStr = req.str();
    ssize_t total = 0;
    while (total < (ssize_t)reqStr.size()) {
        ssize_t n = ::send(sockfd, reqStr.data() + total, reqStr.size() - total, 0);
        if (n <= 0) {
            ::close(sockfd);
            return false;
        }
        total += n;
    }

    // 读取响应
    char buf[4096];
    std::string response;
    while (true) {
        ssize_t n = ::recv(sockfd, buf, sizeof(buf), 0);
        if (n <= 0) break;
        response.append(buf, buf + n);
        if (response.size() > 8 * 1024 * 1024) break;  // 8MB 上限
    }
    ::close(sockfd);

    if (responseOut) *responseOut = response;
    // 简单判断 2xx
    return response.find("HTTP/1.1 2") != std::string::npos ||
           response.find("HTTP/1.0 2") != std::string::npos;
}

// 从 HTTP 响应中剥离响应头，返回 body 部分
std::string extractHttpBody(const std::string& response) {
    size_t pos = response.find("\r\n\r\n");
    if (pos == std::string::npos) return "";
    std::string body = response.substr(pos + 4);

    // 处理 chunked 传输编码（InfluxDB 常见）
    if (response.find("Transfer-Encoding: chunked") != std::string::npos ||
        response.find("transfer-encoding: chunked") != std::string::npos) {
        std::string decoded;
        size_t i = 0;
        while (i < body.size()) {
            // 读取 chunk size 行
            size_t lineEnd = body.find("\r\n", i);
            if (lineEnd == std::string::npos) break;
            std::string sizeLine = body.substr(i, lineEnd - i);
            size_t chunkSize = 0;
            try {
                chunkSize = std::stoul(sizeLine, nullptr, 16);
            } catch (...) { break; }
            i = lineEnd + 2;
            if (chunkSize == 0) break;
            if (i + chunkSize > body.size()) break;
            decoded.append(body, i, chunkSize);
            i += chunkSize;
            // 跳过 chunk 后的 \r\n
            if (i + 2 <= body.size() && body[i] == '\r' && body[i+1] == '\n') i += 2;
        }
        return decoded;
    }
    return body;
}

} // namespace

void HistoryRecorder::writeInflux(const HistorySnapshot& snap) {
    // Influx Line Protocol
    std::ostringstream lp;
    lp << config_.influx_measurement
       << " qps=" << snap.qps
       << ",connections=" << snap.connections << "i"
       << ",active_connections=" << snap.active_connections << "i"
       << ",queue_size=" << snap.queue_size << "i"
       << ",busy_threads=" << snap.busy_threads << "i"
       << ",avg_response_ms=" << snap.avg_response_ms
       << ",success_rate=" << snap.success_rate
       << ",total_requests=" << snap.total_requests << "i"
       << ",bytes_received=" << snap.bytes_received << "i"
       << ",bytes_sent=" << snap.bytes_sent << "i"
       << " " << snap.timestamp << "000000000";

    std::string url = config_.influx_url + "/api/v2/write?org=" + config_.influx_org +
                      "&bucket=" + config_.influx_bucket + "&precision=ns";
    std::vector<std::string> headers;
    if (!config_.influx_token.empty()) {
        headers.push_back("Authorization: Token " + config_.influx_token);
    }

    std::string resp;
    if (!simpleHttpPost(url, lp.str(), headers, &resp)) {
        LOG_WARN("InfluxDB write failed");
    }
}

// ==================== 查询 ====================

std::vector<HistorySnapshot> HistoryRecorder::query(int64_t fromTs, int64_t toTs,
                                                    size_t maxPoints) {
    if (fromTs > toTs) std::swap(fromTs, toTs);

    std::vector<HistorySnapshot> all;
    switch (config_.backend) {
        case HistoryBackend::CSV: all = queryCsv(fromTs, toTs); break;
        case HistoryBackend::SQLITE: all = querySqlite(fromTs, toTs); break;
        case HistoryBackend::INFLUXDB: all = queryInflux(fromTs, toTs); break;
    }

    // 升序排序
    std::sort(all.begin(), all.end(),
              [](const HistorySnapshot& a, const HistorySnapshot& b) {
                  return a.timestamp < b.timestamp;
              });

    // 均匀采样
    if (maxPoints > 0 && all.size() > maxPoints) {
        std::vector<HistorySnapshot> sampled;
        sampled.reserve(maxPoints);
        double step = static_cast<double>(all.size()) / maxPoints;
        for (size_t i = 0; i < maxPoints; ++i) {
            size_t idx = static_cast<size_t>(i * step);
            if (idx >= all.size()) idx = all.size() - 1;
            sampled.push_back(all[idx]);
        }
        return sampled;
    }
    return all;
}

std::string HistoryRecorder::trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    size_t b = s.find_last_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    return s.substr(a, b - a + 1);
}

std::vector<HistorySnapshot> HistoryRecorder::queryCsv(int64_t fromTs, int64_t toTs) {
    std::vector<HistorySnapshot> result;
    std::lock_guard<std::mutex> lock(fileMutex_);
    std::ifstream ifs(config_.csv_path);
    if (!ifs.is_open()) return result;

    std::string line;
    bool first = true;
    while (std::getline(ifs, line)) {
        if (first) { first = false; continue; }  // 跳过表头
        if (line.empty()) continue;

        std::vector<std::string> fields;
        std::string cur;
        for (char c : line) {
            if (c == ',') { fields.push_back(cur); cur.clear(); }
            else cur.push_back(c);
        }
        fields.push_back(cur);
        if (fields.size() < 11) continue;

        try {
            HistorySnapshot s{};
            s.timestamp = std::stoll(trim(fields[0]));
            if (s.timestamp < fromTs || s.timestamp > toTs) continue;
            s.qps = std::stod(trim(fields[1]));
            s.connections = std::stoll(trim(fields[2]));
            s.active_connections = std::stoll(trim(fields[3]));
            s.queue_size = std::stoll(trim(fields[4]));
            s.busy_threads = std::stoll(trim(fields[5]));
            s.avg_response_ms = std::stod(trim(fields[6]));
            s.success_rate = std::stod(trim(fields[7]));
            s.total_requests = std::stoll(trim(fields[8]));
            s.bytes_received = std::stoll(trim(fields[9]));
            s.bytes_sent = std::stoll(trim(fields[10]));
            result.push_back(s);
        } catch (...) {
            // 跳过无效行
        }
    }
    return result;
}

std::vector<HistorySnapshot> HistoryRecorder::querySqlite(int64_t fromTs, int64_t toTs) {
    std::vector<HistorySnapshot> result;
#ifdef HCS_HAVE_SQLITE3
    std::lock_guard<std::mutex> lock(fileMutex_);
    sqlite3* db = nullptr;
    if (sqlite3_open(config_.sqlite_path.c_str(), &db) != SQLITE_OK) {
        if (db) sqlite3_close(db);
        return result;
    }
    const char* sql =
        "SELECT timestamp,qps,connections,active_connections,queue_size,busy_threads,"
        "avg_response_ms,success_rate,total_requests,bytes_received,bytes_sent "
        "FROM history WHERE timestamp BETWEEN ? AND ? ORDER BY timestamp ASC;";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_int64(stmt, 1, fromTs);
        sqlite3_bind_int64(stmt, 2, toTs);
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            HistorySnapshot s{};
            s.timestamp = sqlite3_column_int64(stmt, 0);
            s.qps = sqlite3_column_double(stmt, 1);
            s.connections = sqlite3_column_int64(stmt, 2);
            s.active_connections = sqlite3_column_int64(stmt, 3);
            s.queue_size = sqlite3_column_int64(stmt, 4);
            s.busy_threads = sqlite3_column_int64(stmt, 5);
            s.avg_response_ms = sqlite3_column_double(stmt, 6);
            s.success_rate = sqlite3_column_double(stmt, 7);
            s.total_requests = sqlite3_column_int64(stmt, 8);
            s.bytes_received = sqlite3_column_int64(stmt, 9);
            s.bytes_sent = sqlite3_column_int64(stmt, 10);
            result.push_back(s);
        }
        sqlite3_finalize(stmt);
    }
    sqlite3_close(db);
#else
    (void)fromTs; (void)toTs;
#endif
    return result;
}

std::vector<HistorySnapshot> HistoryRecorder::queryInflux(int64_t fromTs, int64_t toTs) {
    std::vector<HistorySnapshot> result;

    // 通过 InfluxDB v2 Flux 查询接口拉取数据，返回 application/csv 格式
    // 使用 pivot 把每个 _field 转成一列，便于解析
    std::ostringstream flux;
    flux << "from(bucket:\"" << config_.influx_bucket << "\") "
         << "|> range(start: " << fromTs << ", stop: " << (toTs + 1) << ") "
         << "|> filter(fn: (r) => r._measurement == \"" << config_.influx_measurement << "\") "
         << "|> pivot(rowKey:[\"_time\"], columnKey:[\"_field\"], valueColumn:\"_value\") "
         << "|> sort(columns:[\"_time\"])";

    // Influx Flux 查询使用 application/json body: {"query": "...", "type": "flux"}
    // 这里使用更简单的 application/vnd.flux Content-Type，可直接传 raw flux
    std::string url = config_.influx_url + "/api/v2/query?org=" + config_.influx_org;
    std::vector<std::string> headers;
    if (!config_.influx_token.empty()) {
        headers.push_back("Authorization: Token " + config_.influx_token);
    }

    std::string raw;
    bool ok = simpleHttpPost(url, flux.str(), headers, &raw, "application/vnd.flux");
    if (!ok) {
        LOG_WARN("InfluxDB query failed (network or auth)");
        return result;
    }

    std::string body = extractHttpBody(raw);
    if (body.empty()) {
        LOG_WARN("InfluxDB query returned empty body");
        return result;
    }

    // 解析 Annotated CSV：跳过以 # 开头的注释行，第一条非注释行是表头
    std::istringstream ss(body);
    std::string line;
    std::vector<std::string> headerCols;
    while (std::getline(ss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        if (line[0] == '#') continue;  // annotation 行
        // 第一行非 # 行就是表头
        std::string cell;
        std::vector<std::string> cells;
        for (char c : line) {
            if (c == ',') { cells.push_back(cell); cell.clear(); }
            else cell.push_back(c);
        }
        cells.push_back(cell);
        headerCols = cells;
        break;
    }
    if (headerCols.empty()) return result;

    // 找到字段列索引
    auto findCol = [&headerCols](const std::string& name) -> int {
        for (size_t i = 0; i < headerCols.size(); ++i) {
            if (headerCols[i] == name) return static_cast<int>(i);
        }
        return -1;
    };

    int idxTime = findCol("_time");
    int idxQps = findCol("qps");
    int idxConn = findCol("connections");
    int idxActive = findCol("active_connections");
    int idxQueue = findCol("queue_size");
    int idxBusy = findCol("busy_threads");
    int idxAvg = findCol("avg_response_ms");
    int idxSucc = findCol("success_rate");
    int idxTotal = findCol("total_requests");
    int idxRx = findCol("bytes_received");
    int idxTx = findCol("bytes_sent");

    auto safeGet = [](const std::vector<std::string>& v, int idx) -> std::string {
        if (idx < 0 || idx >= (int)v.size()) return "";
        return v[idx];
    };
    auto toLL = [](const std::string& s) -> int64_t {
        if (s.empty()) return 0;
        try { return std::stoll(s); } catch (...) { return 0; }
    };
    auto toDouble = [](const std::string& s) -> double {
        if (s.empty()) return 0.0;
        try { return std::stod(s); } catch (...) { return 0.0; }
    };

    // 将 RFC3339 时间字符串转换为 Unix 秒
    auto parseTime = [](const std::string& s) -> int64_t {
        if (s.empty()) return 0;
        std::tm tm{};
        // 形如 2024-05-12T08:30:00Z 或 2024-05-12T08:30:00.123456789Z
        if (sscanf(s.c_str(), "%d-%d-%dT%d:%d:%d",
                   &tm.tm_year, &tm.tm_mon, &tm.tm_mday,
                   &tm.tm_hour, &tm.tm_min, &tm.tm_sec) != 6) {
            return 0;
        }
        tm.tm_year -= 1900;
        tm.tm_mon -= 1;
#if defined(__APPLE__) || defined(__linux__)
        return static_cast<int64_t>(timegm(&tm));
#else
        return static_cast<int64_t>(::mktime(&tm));
#endif
    };

    while (std::getline(ss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        if (line[0] == '#') continue;

        std::vector<std::string> cells;
        std::string cell;
        for (char c : line) {
            if (c == ',') { cells.push_back(cell); cell.clear(); }
            else cell.push_back(c);
        }
        cells.push_back(cell);

        HistorySnapshot s{};
        s.timestamp = parseTime(safeGet(cells, idxTime));
        if (s.timestamp == 0) continue;
        if (s.timestamp < fromTs || s.timestamp > toTs) continue;

        s.qps = toDouble(safeGet(cells, idxQps));
        s.connections = toLL(safeGet(cells, idxConn));
        s.active_connections = toLL(safeGet(cells, idxActive));
        s.queue_size = toLL(safeGet(cells, idxQueue));
        s.busy_threads = toLL(safeGet(cells, idxBusy));
        s.avg_response_ms = toDouble(safeGet(cells, idxAvg));
        s.success_rate = toDouble(safeGet(cells, idxSucc));
        s.total_requests = toLL(safeGet(cells, idxTotal));
        s.bytes_received = toLL(safeGet(cells, idxRx));
        s.bytes_sent = toLL(safeGet(cells, idxTx));
        result.push_back(s);
    }
    return result;
}

// ==================== 保留策略 ====================

void HistoryRecorder::enforceRetention() {
    auto now = std::chrono::system_clock::now().time_since_epoch();
    int64_t nowSec = std::chrono::duration_cast<std::chrono::seconds>(now).count();
    int64_t cutoff = nowSec - static_cast<int64_t>(config_.retention_days) * 86400;

    if (config_.backend == HistoryBackend::CSV) {
        enforceRetentionCsv(cutoff);
    } else if (config_.backend == HistoryBackend::SQLITE) {
        enforceRetentionSqlite(cutoff);
    }
    // InfluxDB 由其自身保留策略管理
}

void HistoryRecorder::enforceRetentionCsv(int64_t cutoffTs) {
    std::lock_guard<std::mutex> lock(fileMutex_);
    std::ifstream ifs(config_.csv_path);
    if (!ifs.is_open()) return;

    std::string tmpPath = config_.csv_path + ".tmp";
    std::ofstream ofs(tmpPath, std::ios::out | std::ios::trunc);
    if (!ofs.is_open()) return;

    std::string line;
    bool first = true;
    while (std::getline(ifs, line)) {
        if (first) {
            ofs << line << "\n";
            first = false;
            continue;
        }
        if (line.empty()) continue;

        size_t comma = line.find(',');
        if (comma == std::string::npos) continue;
        try {
            int64_t ts = std::stoll(line.substr(0, comma));
            if (ts >= cutoffTs) ofs << line << "\n";
        } catch (...) {}
    }
    ifs.close();
    ofs.close();
    std::rename(tmpPath.c_str(), config_.csv_path.c_str());
    LOG_INFO("History retention applied (CSV), cutoff=" + std::to_string(cutoffTs));
}

void HistoryRecorder::enforceRetentionSqlite(int64_t cutoffTs) {
#ifdef HCS_HAVE_SQLITE3
    std::lock_guard<std::mutex> lock(fileMutex_);
    sqlite3* db = nullptr;
    if (sqlite3_open(config_.sqlite_path.c_str(), &db) != SQLITE_OK) {
        if (db) sqlite3_close(db);
        return;
    }
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db, "DELETE FROM history WHERE timestamp < ?;",
                           -1, &stmt, nullptr) == SQLITE_OK) {
        sqlite3_bind_int64(stmt, 1, cutoffTs);
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
    }
    sqlite3_close(db);
    LOG_INFO("History retention applied (SQLite), cutoff=" + std::to_string(cutoffTs));
#else
    (void)cutoffTs;
#endif
}

// ==================== 工具 ====================

bool HistoryRecorder::ensureParentDir(const std::string& path) {
    size_t pos = path.find_last_of('/');
    if (pos == std::string::npos) return true;
    std::string dir = path.substr(0, pos);
    if (dir.empty()) return true;

    // 递归创建
    std::string acc;
    for (size_t i = 0; i < dir.size(); ++i) {
        if (dir[i] == '/' && !acc.empty()) {
            mkdir(acc.c_str(), 0755);
        }
        acc.push_back(dir[i]);
    }
    mkdir(acc.c_str(), 0755);
    return true;
}

// ==================== API 路由 ====================

void registerHistoryRoutes(HttpHandler& handler) {
    // GET /api/history?range=1h|6h|24h|custom&from=...&to=...&max_points=...
    handler.get("/api/history", [](const HttpRequest& req, HttpResponse& res) {
        auto& rec = HistoryRecorder::getInstance();

        auto now = std::chrono::system_clock::now().time_since_epoch();
        int64_t nowSec = std::chrono::duration_cast<std::chrono::seconds>(now).count();

        std::string range = req.getParam("range");
        int64_t fromTs = 0, toTs = nowSec;

        if (range == "1h") fromTs = nowSec - 3600;
        else if (range == "6h") fromTs = nowSec - 6 * 3600;
        else if (range == "24h" || range == "1d") fromTs = nowSec - 24 * 3600;
        else if (range == "7d") fromTs = nowSec - 7 * 24 * 3600;
        else {
            // custom
            std::string fromStr = req.getParam("from");
            std::string toStr = req.getParam("to");
            if (!fromStr.empty()) fromTs = std::atoll(fromStr.c_str());
            if (!toStr.empty()) toTs = std::atoll(toStr.c_str());
            if (fromTs == 0) fromTs = nowSec - 3600;
        }

        size_t maxPoints = 500;
        std::string mp = req.getParam("max_points");
        if (!mp.empty()) {
            int v = std::atoi(mp.c_str());
            if (v > 0 && v <= 5000) maxPoints = static_cast<size_t>(v);
        }

        auto data = rec.query(fromTs, toTs, maxPoints);

        std::ostringstream points;
        points << "[";
        for (size_t i = 0; i < data.size(); ++i) {
            const auto& s = data[i];
            if (i > 0) points << ",";
            points << "{\"timestamp\":" << s.timestamp
                   << ",\"qps\":" << std::fixed << std::setprecision(2) << s.qps
                   << ",\"connections\":" << s.connections
                   << ",\"active_connections\":" << s.active_connections
                   << ",\"queue_size\":" << s.queue_size
                   << ",\"busy_threads\":" << s.busy_threads
                   << ",\"avg_response_ms\":" << std::fixed << std::setprecision(2)
                       << s.avg_response_ms
                   << ",\"success_rate\":" << std::fixed << std::setprecision(2)
                       << s.success_rate
                   << ",\"total_requests\":" << s.total_requests
                   << ",\"bytes_received\":" << s.bytes_received
                   << ",\"bytes_sent\":" << s.bytes_sent << "}";
        }
        points << "]";

        std::ostringstream out;
        out << "{\"from\":" << fromTs
            << ",\"to\":" << toTs
            << ",\"count\":" << data.size()
            << ",\"backend\":\""
            << HistoryRecorder::backendToString(rec.getConfig().backend) << "\""
            << ",\"retention_days\":" << rec.getConfig().retention_days
            << ",\"interval_seconds\":" << rec.getConfig().interval_seconds
            << ",\"points\":" << points.str()
            << "}";
        res.setJson(out.str());
    });

    // GET /api/history/config - 获取当前配置
    handler.get("/api/history/config", [](const HttpRequest&, HttpResponse& res) {
        auto& rec = HistoryRecorder::getInstance();
        const auto& cfg = rec.getConfig();
        std::ostringstream out;
        out << "{\"enabled\":" << (cfg.enabled ? "true" : "false")
            << ",\"backend\":\"" << HistoryRecorder::backendToString(cfg.backend) << "\""
            << ",\"interval_seconds\":" << cfg.interval_seconds
            << ",\"retention_days\":" << cfg.retention_days
            << ",\"running\":" << (rec.isRunning() ? "true" : "false") << "}";
        res.setJson(out.str());
    });

    LOG_INFO("History API routes registered");
}

} // namespace hcs
