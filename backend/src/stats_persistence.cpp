#include "stats_persistence.h"
#include "stats_collector.h"
#include "http_handler.h"
#include "logger.h"
#include <sstream>
#include <iomanip>
#include <ctime>
#include <fstream>
#include <algorithm>
#include <cerrno>
#include <sys/stat.h>
#include <sys/types.h>
#include <cstring>
#include <netdb.h>
#include <unistd.h>

#ifdef USE_SQLITE
#include <sqlite3.h>
#endif

namespace hcs {

static std::string getCurrentTimestamp() {
    auto now = std::chrono::system_clock::now();
    auto time = std::chrono::system_clock::to_time_t(now);
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        now.time_since_epoch()) % 1000;
    std::ostringstream ss;
    ss << std::put_time(std::localtime(&time), "%Y-%m-%dT%H:%M:%S")
       << "." << std::setfill('0') << std::setw(3) << ms.count();
    return ss.str();
}

static std::string getTimestampDaysAgo(int days) {
    auto now = std::chrono::system_clock::now();
    auto ago = now - std::chrono::hours(24 * days);
    auto time = std::chrono::system_clock::to_time_t(ago);
    std::ostringstream ss;
    ss << std::put_time(std::localtime(&time), "%Y-%m-%dT%H:%M:%S.000");
    return ss.str();
}

static bool ensureDirectoryExists(const std::string& filePath) {
    size_t pos = filePath.rfind('/');
    if (pos == std::string::npos) return true;
    std::string dir = filePath.substr(0, pos);

    auto createDir = [](const std::string& path, auto& self) -> bool {
        if (path.empty()) return true;
        struct stat st;
        if (stat(path.c_str(), &st) == 0) {
            return S_ISDIR(st.st_mode);
        }
        size_t parentPos = path.rfind('/');
        if (parentPos != std::string::npos) {
            if (!self(path.substr(0, parentPos), self)) return false;
        }
        return mkdir(path.c_str(), 0755) == 0 || errno == EEXIST;
    };
    return createDir(dir, createDir);
}

static std::string trimString(const std::string& s) {
    size_t start = s.find_first_not_of(" \t\n\r\"");
    size_t end = s.find_last_not_of(" \t\n\r\"");
    if (start == std::string::npos) return "";
    return s.substr(start, end - start + 1);
}

std::unordered_map<std::string, std::string> parseSimpleJson(const std::string& json) {
    std::unordered_map<std::string, std::string> result;
    std::string content = json;
    if (content.empty()) return result;

    size_t startBrace = content.find('{');
    size_t endBrace = content.rfind('}');
    if (startBrace == std::string::npos || endBrace == std::string::npos) return result;
    content = content.substr(startBrace + 1, endBrace - startBrace - 1);

    int depth = 0;
    std::string current;
    for (size_t i = 0; i < content.size(); ++i) {
        char c = content[i];
        if (c == '{' || c == '[') depth++;
        else if (c == '}' || c == ']') depth--;
        else if (c == ',' && depth == 0) {
            size_t colon = current.find(':');
            if (colon != std::string::npos) {
                std::string key = trimString(current.substr(0, colon));
                std::string value = trimString(current.substr(colon + 1));
                result[key] = value;
            }
            current.clear();
            continue;
        }
        current += c;
    }
    if (!current.empty()) {
        size_t colon = current.find(':');
        if (colon != std::string::npos) {
            std::string key = trimString(current.substr(0, colon));
            std::string value = trimString(current.substr(colon + 1));
            result[key] = value;
        }
    }
    return result;
}

std::string snapshotToJson(const StatsSnapshot& s) {
    JsonBuilder json;
    json.add("timestamp", s.timestamp)
        .add("qps", s.qps)
        .add("avg_response_ms", s.avgResponseMs)
        .add("success_rate", s.successRate)
        .add("current_connections", s.currentConnections)
        .add("active_connections", s.activeConnections)
        .add("total_connections", s.totalConnections)
        .add("busy_threads", s.busyThreads)
        .add("queue_size", s.queueSize)
        .add("total_blocks", s.totalBlocks)
        .add("allocated_blocks", s.allocatedBlocks)
        .add("free_blocks", s.freeBlocks)
        .add("total_requests", s.totalRequests)
        .add("success_requests", s.successRequests)
        .add("failed_requests", s.failedRequests);
    return json.build();
}

// ==================== CSVBackend ====================

CSVBackend::CSVBackend(const std::string& path) : path_(path) {}

bool CSVBackend::init() {
    if (!ensureDirectoryExists(path_)) {
        LOG_ERROR("CSVBackend: Failed to create directory for " + path_);
        return false;
    }

    std::ifstream testFile(path_);
    headerWritten_ = testFile.good() && testFile.peek() != std::ifstream::traits_type::eof();
    testFile.close();

    if (!headerWritten_) {
        std::ofstream file(path_, std::ios::app);
        if (!file.is_open()) {
            LOG_ERROR("CSVBackend: Failed to open " + path_);
            return false;
        }
        file << "timestamp,qps,avg_response_ms,success_rate,"
             << "current_connections,active_connections,total_connections,"
             << "busy_threads,queue_size,"
             << "total_blocks,allocated_blocks,free_blocks,"
             << "total_requests,success_requests,failed_requests\n";
        headerWritten_ = true;
    }

    LOG_INFO("CSVBackend initialized: " + path_);
    return true;
}

bool CSVBackend::store(const StatsSnapshot& snapshot) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::ofstream file(path_, std::ios::app);
    if (!file.is_open()) {
        LOG_ERROR("CSVBackend: Failed to open for writing: " + path_);
        return false;
    }
    file << std::fixed << std::setprecision(2)
         << snapshot.timestamp << ","
         << snapshot.qps << ","
         << snapshot.avgResponseMs << ","
         << snapshot.successRate << ","
         << snapshot.currentConnections << ","
         << snapshot.activeConnections << ","
         << snapshot.totalConnections << ","
         << snapshot.busyThreads << ","
         << snapshot.queueSize << ","
         << snapshot.totalBlocks << ","
         << snapshot.allocatedBlocks << ","
         << snapshot.freeBlocks << ","
         << snapshot.totalRequests << ","
         << snapshot.successRequests << ","
         << snapshot.failedRequests << "\n";
    return true;
}

std::vector<StatsSnapshot> CSVBackend::query(const std::string& start, const std::string& end) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<StatsSnapshot> result;
    std::ifstream file(path_);
    if (!file.is_open()) return result;

    std::string line;
    std::getline(file, line);

    while (std::getline(file, line)) {
        if (line.empty()) continue;
        std::istringstream ss(line);
        std::string field;
        std::vector<std::string> fields;
        while (std::getline(ss, field, ',')) {
            fields.push_back(field);
        }
        if (fields.size() < 15) continue;

        const std::string& ts = fields[0];
        if (!start.empty() && ts < start) continue;
        if (!end.empty() && ts > end) continue;

        StatsSnapshot snap;
        snap.timestamp = ts;
        snap.qps = std::stod(fields[1]);
        snap.avgResponseMs = std::stod(fields[2]);
        snap.successRate = std::stod(fields[3]);
        snap.currentConnections = std::stoll(fields[4]);
        snap.activeConnections = std::stoll(fields[5]);
        snap.totalConnections = std::stoll(fields[6]);
        snap.busyThreads = std::stoll(fields[7]);
        snap.queueSize = std::stoll(fields[8]);
        snap.totalBlocks = std::stoll(fields[9]);
        snap.allocatedBlocks = std::stoll(fields[10]);
        snap.freeBlocks = std::stoll(fields[11]);
        snap.totalRequests = std::stoll(fields[12]);
        snap.successRequests = std::stoll(fields[13]);
        snap.failedRequests = std::stoll(fields[14]);
        result.push_back(snap);
    }
    return result;
}

bool CSVBackend::cleanup(int retentionDays) {
    std::string cutoff = getTimestampDaysAgo(retentionDays);

    std::lock_guard<std::mutex> lock(mutex_);
    std::ifstream inFile(path_);
    if (!inFile.is_open()) return true;

    std::string headerLine;
    std::getline(inFile, headerLine);

    std::vector<std::string> keptLines;
    keptLines.push_back(headerLine);

    std::string line;
    while (std::getline(inFile, line)) {
        if (line.empty()) continue;
        std::string ts = line.substr(0, line.find(','));
        if (ts >= cutoff) {
            keptLines.push_back(line);
        }
    }
    inFile.close();

    std::ofstream outFile(path_, std::ios::trunc);
    if (!outFile.is_open()) return false;
    for (const auto& l : keptLines) {
        outFile << l << "\n";
    }

    LOG_INFO("CSVBackend cleanup: kept " + std::to_string(keptLines.size() - 1) +
             " records, cutoff=" + cutoff);
    return true;
}

// ==================== SQLiteBackend ====================

#ifdef USE_SQLITE

SQLiteBackend::SQLiteBackend(const std::string& path) : path_(path) {}

SQLiteBackend::~SQLiteBackend() {
    if (db_) {
        sqlite3_close(static_cast<sqlite3*>(db_));
        db_ = nullptr;
    }
}

bool SQLiteBackend::init() {
    if (!ensureDirectoryExists(path_)) {
        LOG_ERROR("SQLiteBackend: Failed to create directory for " + path_);
        return false;
    }

    sqlite3* db = nullptr;
    int rc = sqlite3_open(path_.c_str(), &db);
    if (rc != SQLITE_OK) {
        LOG_ERROR("SQLiteBackend: Failed to open database: " + std::string(sqlite3_errmsg(db)));
        if (db) sqlite3_close(db);
        return false;
    }
    db_ = db;

    const char* createSQL = R"(
        CREATE TABLE IF NOT EXISTS stats_snapshots (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            timestamp TEXT NOT NULL,
            qps REAL DEFAULT 0,
            avg_response_ms REAL DEFAULT 0,
            success_rate REAL DEFAULT 100,
            current_connections INTEGER DEFAULT 0,
            active_connections INTEGER DEFAULT 0,
            total_connections INTEGER DEFAULT 0,
            busy_threads INTEGER DEFAULT 0,
            queue_size INTEGER DEFAULT 0,
            total_blocks INTEGER DEFAULT 0,
            allocated_blocks INTEGER DEFAULT 0,
            free_blocks INTEGER DEFAULT 0,
            total_requests INTEGER DEFAULT 0,
            success_requests INTEGER DEFAULT 0,
            failed_requests INTEGER DEFAULT 0
        );
        CREATE INDEX IF NOT EXISTS idx_timestamp ON stats_snapshots(timestamp);
    )";

    char* errMsg = nullptr;
    rc = sqlite3_exec(db, createSQL, nullptr, nullptr, &errMsg);
    if (rc != SQLITE_OK) {
        LOG_ERROR("SQLiteBackend: Failed to create table: " + std::string(errMsg));
        sqlite3_free(errMsg);
        return false;
    }

    sqlite3_exec(db, "PRAGMA journal_mode=WAL;", nullptr, nullptr, nullptr);
    sqlite3_exec(db, "PRAGMA synchronous=NORMAL;", nullptr, nullptr, nullptr);

    LOG_INFO("SQLiteBackend initialized: " + path_);
    return true;
}

bool SQLiteBackend::store(const StatsSnapshot& snapshot) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!db_) return false;

    const char* sql = "INSERT INTO stats_snapshots "
        "(timestamp,qps,avg_response_ms,success_rate,"
        "current_connections,active_connections,total_connections,"
        "busy_threads,queue_size,"
        "total_blocks,allocated_blocks,free_blocks,"
        "total_requests,success_requests,failed_requests) "
        "VALUES (?,?,?,?,?,?,?,?,?,?,?,?,?,?,?);";

    sqlite3_stmt* stmt = nullptr;
    int rc = sqlite3_prepare_v2(static_cast<sqlite3*>(db_), sql, -1, &stmt, nullptr);
    if (rc != SQLITE_OK) {
        LOG_ERROR("SQLiteBackend: Failed to prepare insert: " + std::string(sqlite3_errmsg(static_cast<sqlite3*>(db_))));
        return false;
    }

    sqlite3_bind_text(stmt, 1, snapshot.timestamp.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_double(stmt, 2, snapshot.qps);
    sqlite3_bind_double(stmt, 3, snapshot.avgResponseMs);
    sqlite3_bind_double(stmt, 4, snapshot.successRate);
    sqlite3_bind_int64(stmt, 5, snapshot.currentConnections);
    sqlite3_bind_int64(stmt, 6, snapshot.activeConnections);
    sqlite3_bind_int64(stmt, 7, snapshot.totalConnections);
    sqlite3_bind_int64(stmt, 8, snapshot.busyThreads);
    sqlite3_bind_int64(stmt, 9, snapshot.queueSize);
    sqlite3_bind_int64(stmt, 10, snapshot.totalBlocks);
    sqlite3_bind_int64(stmt, 11, snapshot.allocatedBlocks);
    sqlite3_bind_int64(stmt, 12, snapshot.freeBlocks);
    sqlite3_bind_int64(stmt, 13, snapshot.totalRequests);
    sqlite3_bind_int64(stmt, 14, snapshot.successRequests);
    sqlite3_bind_int64(stmt, 15, snapshot.failedRequests);

    rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);

    if (rc != SQLITE_DONE) {
        LOG_ERROR("SQLiteBackend: Insert failed: " + std::string(sqlite3_errmsg(static_cast<sqlite3*>(db_))));
        return false;
    }
    return true;
}

std::vector<StatsSnapshot> SQLiteBackend::query(const std::string& start, const std::string& end) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<StatsSnapshot> result;
    if (!db_) return result;

    std::string sql = "SELECT timestamp,qps,avg_response_ms,success_rate,"
        "current_connections,active_connections,total_connections,"
        "busy_threads,queue_size,"
        "total_blocks,allocated_blocks,free_blocks,"
        "total_requests,success_requests,failed_requests "
        "FROM stats_snapshots WHERE 1=1";
    if (!start.empty()) sql += " AND timestamp >= ?";
    if (!end.empty()) sql += " AND timestamp <= ?";
    sql += " ORDER BY timestamp ASC";

    sqlite3_stmt* stmt = nullptr;
    int rc = sqlite3_prepare_v2(static_cast<sqlite3*>(db_), sql.c_str(), -1, &stmt, nullptr);
    if (rc != SQLITE_OK) return result;

    int paramIdx = 1;
    if (!start.empty()) sqlite3_bind_text(stmt, paramIdx++, start.c_str(), -1, SQLITE_TRANSIENT);
    if (!end.empty()) sqlite3_bind_text(stmt, paramIdx++, end.c_str(), -1, SQLITE_TRANSIENT);

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        StatsSnapshot snap;
        snap.timestamp = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
        snap.qps = sqlite3_column_double(stmt, 1);
        snap.avgResponseMs = sqlite3_column_double(stmt, 2);
        snap.successRate = sqlite3_column_double(stmt, 3);
        snap.currentConnections = sqlite3_column_int64(stmt, 4);
        snap.activeConnections = sqlite3_column_int64(stmt, 5);
        snap.totalConnections = sqlite3_column_int64(stmt, 6);
        snap.busyThreads = sqlite3_column_int64(stmt, 7);
        snap.queueSize = sqlite3_column_int64(stmt, 8);
        snap.totalBlocks = sqlite3_column_int64(stmt, 9);
        snap.allocatedBlocks = sqlite3_column_int64(stmt, 10);
        snap.freeBlocks = sqlite3_column_int64(stmt, 11);
        snap.totalRequests = sqlite3_column_int64(stmt, 12);
        snap.successRequests = sqlite3_column_int64(stmt, 13);
        snap.failedRequests = sqlite3_column_int64(stmt, 14);
        result.push_back(snap);
    }
    sqlite3_finalize(stmt);
    return result;
}

bool SQLiteBackend::cleanup(int retentionDays) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!db_) return false;

    std::string cutoff = getTimestampDaysAgo(retentionDays);
    std::string sql = "DELETE FROM stats_snapshots WHERE timestamp < ?;";

    sqlite3_stmt* stmt = nullptr;
    int rc = sqlite3_prepare_v2(static_cast<sqlite3*>(db_), sql.c_str(), -1, &stmt, nullptr);
    if (rc != SQLITE_OK) return false;

    sqlite3_bind_text(stmt, 1, cutoff.c_str(), -1, SQLITE_TRANSIENT);
    rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);

    if (rc == SQLITE_DONE) {
        sqlite3_exec(static_cast<sqlite3*>(db_), "VACUUM;", nullptr, nullptr, nullptr);
        LOG_INFO("SQLiteBackend cleanup: removed records before " + cutoff);
        return true;
    }
    return false;
}

#endif // USE_SQLITE

// ==================== InfluxDBBackend ====================

InfluxDBBackend::InfluxDBBackend(const std::string& url, const std::string& token,
                                 const std::string& org, const std::string& bucket)
    : url_(url), token_(token), org_(org), bucket_(bucket) {
    parseUrl(url);
}

void InfluxDBBackend::parseUrl(const std::string& url) {
    std::string u = url;
    if (u.find("http://") == 0) u = u.substr(7);
    else if (u.find("https://") == 0) u = u.substr(8);

    size_t colonPos = u.find(':');
    size_t slashPos = u.find('/');

    if (colonPos != std::string::npos && (slashPos == std::string::npos || colonPos < slashPos)) {
        host_ = u.substr(0, colonPos);
        std::string portStr = (slashPos != std::string::npos)
            ? u.substr(colonPos + 1, slashPos - colonPos - 1)
            : u.substr(colonPos + 1);
        port_ = std::stoi(portStr);
    } else {
        host_ = (slashPos != std::string::npos) ? u.substr(0, slashPos) : u;
        port_ = 8086;
    }
}

bool InfluxDBBackend::init() {
    LOG_INFO("InfluxDBBackend initialized: " + url_ + " org=" + org_ + " bucket=" + bucket_);
    return true;
}

bool InfluxDBBackend::sendHttpRequest(const std::string& method, const std::string& path,
                                       const std::string& contentType, const std::string& body,
                                       std::string& response) {
    struct addrinfo hints{}, *result;
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    std::string portStr = std::to_string(port_);
    int rc = getaddrinfo(host_.c_str(), portStr.c_str(), &hints, &result);
    if (rc != 0) {
        LOG_ERROR("InfluxDBBackend: DNS resolution failed: " + std::string(gai_strerror(rc)));
        return false;
    }

    int sockfd = socket(result->ai_family, result->ai_socktype, result->ai_protocol);
    if (sockfd < 0) {
        freeaddrinfo(result);
        LOG_ERROR("InfluxDBBackend: Socket creation failed");
        return false;
    }

    struct timeval tv;
    tv.tv_sec = 5;
    tv.tv_usec = 0;
    setsockopt(sockfd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(sockfd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    if (connect(sockfd, result->ai_addr, result->ai_addrlen) < 0) {
        freeaddrinfo(result);
        close(sockfd);
        LOG_ERROR("InfluxDBBackend: Connection failed to " + host_ + ":" + portStr);
        return false;
    }
    freeaddrinfo(result);

    std::ostringstream request;
    request << method << " " << path << " HTTP/1.1\r\n"
            << "Host: " << host_ << ":" << port_ << "\r\n"
            << "Authorization: Token " << token_ << "\r\n"
            << "Content-Type: " << contentType << "\r\n"
            << "Content-Length: " << body.size() << "\r\n"
            << "Connection: close\r\n\r\n"
            << body;

    std::string reqStr = request.str();
    ssize_t sent = ::send(sockfd, reqStr.c_str(), reqStr.size(), 0);
    if (sent < 0) {
        close(sockfd);
        LOG_ERROR("InfluxDBBackend: Send failed");
        return false;
    }

    char buf[4096];
    response.clear();
    ssize_t n;
    while ((n = recv(sockfd, buf, sizeof(buf), 0)) > 0) {
        response.append(buf, n);
    }
    close(sockfd);

    return response.find("200") != std::string::npos ||
           response.find("204") != std::string::npos;
}

bool InfluxDBBackend::store(const StatsSnapshot& snapshot) {
    std::lock_guard<std::mutex> lock(mutex_);

    std::ostringstream line;
    line << std::fixed << std::setprecision(2);
    line << "server_stats"
         << " qps=" << snapshot.qps
         << ",avg_response_ms=" << snapshot.avgResponseMs
         << ",success_rate=" << snapshot.successRate
         << ",current_connections=" << snapshot.currentConnections << "i"
         << ",active_connections=" << snapshot.activeConnections << "i"
         << ",total_connections=" << snapshot.totalConnections << "i"
         << ",busy_threads=" << snapshot.busyThreads << "i"
         << ",queue_size=" << snapshot.queueSize << "i"
         << ",total_blocks=" << snapshot.totalBlocks << "i"
         << ",allocated_blocks=" << snapshot.allocatedBlocks << "i"
         << ",free_blocks=" << snapshot.freeBlocks << "i"
         << ",total_requests=" << snapshot.totalRequests << "i"
         << ",success_requests=" << snapshot.successRequests << "i"
         << ",failed_requests=" << snapshot.failedRequests << "i";

    std::string path = "/api/v2/write?org=" + org_ + "&bucket=" + bucket_ + "&precision=ms";
    std::string response;
    bool ok = sendHttpRequest("POST", path, "text/plain; charset=utf-8", line.str(), response);
    if (!ok) {
        LOG_WARN("InfluxDBBackend: Store failed");
    }
    return ok;
}

std::vector<StatsSnapshot> InfluxDBBackend::query(const std::string& start, const std::string& end) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<StatsSnapshot> result;

    std::ostringstream flux;
    flux << "from(bucket: \"" << bucket_ << "\")\n"
         << "  |> range(start: " << start << ", stop: " << end << ")\n"
         << "  |> filter(fn: (r) => r._measurement == \"server_stats\")\n"
         << "  |> pivot(rowKey: [\"_time\"], columnKey: [\"_field\"], valueColumn: \"_value\")";

    std::string path = "/api/v2/query?org=" + org_;
    std::string response;
    bool ok = sendHttpRequest("POST", path, "application/vnd.flux", flux.str(), response);
    if (!ok) {
        LOG_WARN("InfluxDBBackend: Query failed");
        return result;
    }

    size_t bodyStart = response.find("\r\n\r\n");
    if (bodyStart == std::string::npos) return result;
    std::string body = response.substr(bodyStart + 4);

    std::istringstream iss(body);
    std::string headerLine;
    std::getline(iss, headerLine);

    std::vector<std::string> headers;
    std::istringstream hss(headerLine);
    std::string h;
    while (std::getline(hss, h, ',')) headers.push_back(h);

    auto findCol = [&](const std::string& name) -> int {
        for (int i = 0; i < (int)headers.size(); ++i)
            if (headers[i].find(name) != std::string::npos) return i;
        return -1;
    };

    int timeCol = findCol("_time");
    int qpsCol = findCol("qps");
    int connCol = findCol("current_connections");
    int queueCol = findCol("queue_size");
    int avgRespCol = findCol("avg_response_ms");
    int successRateCol = findCol("success_rate");
    int activeConnCol = findCol("active_connections");
    int totalConnCol = findCol("total_connections");
    int busyThreadsCol = findCol("busy_threads");
    int totalBlocksCol = findCol("total_blocks");
    int allocatedCol = findCol("allocated_blocks");
    int freeCol = findCol("free_blocks");
    int totalReqCol = findCol("total_requests");
    int successReqCol = findCol("success_requests");
    int failedReqCol = findCol("failed_requests");

    std::string line;
    while (std::getline(iss, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::vector<std::string> cols;
        std::istringstream lss(line);
        std::string col;
        while (std::getline(lss, col, ',')) cols.push_back(col);
        if ((int)cols.size() < (int)headers.size()) continue;

        StatsSnapshot snap;
        auto getVal = [&](int idx, int64_t defVal = 0) -> int64_t {
            if (idx < 0 || idx >= (int)cols.size()) return defVal;
            try { return std::stoll(cols[idx]); } catch (...) { return defVal; }
        };
        auto getDbl = [&](int idx, double defVal = 0) -> double {
            if (idx < 0 || idx >= (int)cols.size()) return defVal;
            try { return std::stod(cols[idx]); } catch (...) { return defVal; }
        };
        auto getStr = [&](int idx) -> std::string {
            if (idx < 0 || idx >= (int)cols.size()) return "";
            return cols[idx];
        };

        snap.timestamp = getStr(timeCol);
        snap.qps = getDbl(qpsCol);
        snap.avgResponseMs = getDbl(avgRespCol);
        snap.successRate = getDbl(successRateCol);
        snap.currentConnections = getVal(connCol);
        snap.activeConnections = getVal(activeConnCol);
        snap.totalConnections = getVal(totalConnCol);
        snap.busyThreads = getVal(busyThreadsCol);
        snap.queueSize = getVal(queueCol);
        snap.totalBlocks = getVal(totalBlocksCol);
        snap.allocatedBlocks = getVal(allocatedCol);
        snap.freeBlocks = getVal(freeCol);
        snap.totalRequests = getVal(totalReqCol);
        snap.successRequests = getVal(successReqCol);
        snap.failedRequests = getVal(failedReqCol);
        result.push_back(snap);
    }
    return result;
}

bool InfluxDBBackend::cleanup(int retentionDays) {
    (void)retentionDays;
    LOG_INFO("InfluxDBBackend: Cleanup is managed by InfluxDB retention policy");
    return true;
}

// ==================== StatsPersistence ====================

StatsPersistence& StatsPersistence::getInstance() {
    static StatsPersistence instance;
    return instance;
}

StatsPersistence::~StatsPersistence() {
    stop();
}

std::unique_ptr<PersistenceBackend> StatsPersistence::createBackend(const PersistenceConfig& config) {
    if (config.backend == "csv") {
        return std::make_unique<CSVBackend>(config.csvPath);
    }
#ifdef USE_SQLITE
    else if (config.backend == "sqlite") {
        return std::make_unique<SQLiteBackend>(config.sqlitePath);
    }
#endif
    else if (config.backend == "influxdb") {
        return std::make_unique<InfluxDBBackend>(
            config.influxdbUrl, config.influxdbToken,
            config.influxdbOrg, config.influxdbBucket);
    }
    else {
        LOG_WARN("Unknown backend: " + config.backend + ", falling back to CSV");
        return std::make_unique<CSVBackend>(config.csvPath);
    }
}

void StatsPersistence::init(const PersistenceConfig& config) {
    std::lock_guard<std::mutex> lock(mutex_);
    config_ = config;
    backend_ = createBackend(config);

    if (!backend_->init()) {
        LOG_ERROR("Failed to initialize persistence backend: " + config.backend);
        backend_.reset();
        return;
    }

    initialized_.store(true);
    LOG_INFO("StatsPersistence initialized with backend: " + config.backend);
}

void StatsPersistence::start() {
    if (!initialized_.load()) {
        LOG_WARN("StatsPersistence not initialized, cannot start");
        return;
    }
    if (running_.load()) return;

    running_.store(true);

    snapshotThread_ = std::thread(&StatsPersistence::snapshotThreadFunc, this);
    cleanupThread_ = std::thread(&StatsPersistence::cleanupThreadFunc, this);

    LOG_INFO("StatsPersistence started (interval=" +
             std::to_string(config_.snapshotIntervalSeconds) + "s, retention=" +
             std::to_string(config_.retentionDays) + "d)");
}

void StatsPersistence::stop() {
    if (!running_.load()) return;

    running_.store(false);

    if (snapshotThread_.joinable()) snapshotThread_.join();
    if (cleanupThread_.joinable()) cleanupThread_.join();

    LOG_INFO("StatsPersistence stopped");
}

StatsSnapshot StatsPersistence::takeSnapshot() {
    auto stats = StatsCollector::getInstance().getStats();

    StatsSnapshot snap;
    snap.timestamp = getCurrentTimestamp();
    snap.qps = stats.qps;
    snap.avgResponseMs = stats.avgResponseMs;
    snap.successRate = stats.successRate;
    snap.currentConnections = static_cast<int64_t>(stats.connections.currentConnections);
    snap.activeConnections = static_cast<int64_t>(stats.connections.activeConnections);
    snap.totalConnections = static_cast<int64_t>(stats.connections.totalConnections);
    snap.busyThreads = static_cast<int64_t>(stats.threadPool.busyThreads);
    snap.queueSize = static_cast<int64_t>(stats.threadPool.queueSize);
    snap.totalRequests = stats.totalRequests;
    snap.successRequests = stats.successRequests;
    snap.failedRequests = stats.failedRequests;

    int64_t totalBlocks = 0, allocatedBlocks = 0, freeBlocks = 0;
    for (const auto& pool : stats.memoryPools) {
        totalBlocks += static_cast<int64_t>(pool.totalBlocks);
        allocatedBlocks += static_cast<int64_t>(pool.allocatedBlocks);
        freeBlocks += static_cast<int64_t>(pool.freeBlocks);
    }
    snap.totalBlocks = totalBlocks;
    snap.allocatedBlocks = allocatedBlocks;
    snap.freeBlocks = freeBlocks;

    return snap;
}

void StatsPersistence::snapshotThreadFunc() {
    while (running_.load()) {
        auto snap = takeSnapshot();

        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (backend_) {
                if (!backend_->store(snap)) {
                    LOG_ERROR("Failed to store stats snapshot");
                }
            }
        }

        for (int i = 0; i < config_.snapshotIntervalSeconds && running_.load(); ++i) {
            std::this_thread::sleep_for(std::chrono::seconds(1));
        }
    }
}

void StatsPersistence::cleanupThreadFunc() {
    while (running_.load()) {
        for (int i = 0; i < 3600 && running_.load(); ++i) {
            std::this_thread::sleep_for(std::chrono::seconds(1));
        }
        if (!running_.load()) break;

        std::lock_guard<std::mutex> lock(mutex_);
        if (backend_) {
            backend_->cleanup(config_.retentionDays);
        }
    }
}

std::vector<StatsSnapshot> StatsPersistence::query(const std::string& start, const std::string& end) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!backend_) return {};
    return backend_->query(start, end);
}

PersistenceConfig StatsPersistence::getConfig() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return config_;
}

bool StatsPersistence::updateConfig(const PersistenceConfig& config) {
    std::lock_guard<std::mutex> lock(mutex_);

    bool needRecreate = (config.backend != config_.backend);
    config_ = config;

    if (needRecreate) {
        backend_ = createBackend(config);
        if (!backend_->init()) {
            LOG_ERROR("Failed to initialize new backend: " + config.backend);
            return false;
        }
        LOG_INFO("Persistence backend changed to: " + config.backend);
    }

    return true;
}

// ==================== API Routes ====================

void registerPersistenceRoutes(HttpHandler& handler) {
    handler.get("/api/history", [](const HttpRequest& req, HttpResponse& res) {
        std::string start = req.getParam("start");
        std::string end = req.getParam("end");

        if (start.empty()) {
            start = getTimestampDaysAgo(1);
        }
        if (end.empty()) {
            end = getCurrentTimestamp();
        }

        auto snapshots = StatsPersistence::getInstance().query(start, end);

        std::ostringstream arr;
        arr << "[";
        for (size_t i = 0; i < snapshots.size(); ++i) {
            if (i > 0) arr << ",";
            arr << snapshotToJson(snapshots[i]);
        }
        arr << "]";

        JsonBuilder json;
        json.add("start", start)
            .add("end", end)
            .add("count", static_cast<int64_t>(snapshots.size()))
            .addArray("snapshots", arr.str());

        res.setJson(json.build());
    });

    handler.get("/api/persistence/config", [](const HttpRequest&, HttpResponse& res) {
        auto config = StatsPersistence::getInstance().getConfig();

        JsonBuilder json;
        json.add("backend", config.backend)
            .add("retention_days", static_cast<int64_t>(config.retentionDays))
            .add("snapshot_interval_seconds", static_cast<int64_t>(config.snapshotIntervalSeconds))
            .add("sqlite_path", config.sqlitePath)
            .add("csv_path", config.csvPath)
            .add("influxdb_url", config.influxdbUrl)
            .add("influxdb_org", config.influxdbOrg)
            .add("influxdb_bucket", config.influxdbBucket)
            .add("running", StatsPersistence::getInstance().isRunning());

        res.setJson(json.build());
    });

    handler.post("/api/persistence/config", [](const HttpRequest& req, HttpResponse& res) {
        auto params = parseSimpleJson(req.body);

        auto config = StatsPersistence::getInstance().getConfig();

        if (params.count("backend")) config.backend = params["backend"];
        if (params.count("retention_days"))
            config.retentionDays = std::stoi(params["retention_days"]);
        if (params.count("snapshot_interval_seconds"))
            config.snapshotIntervalSeconds = std::stoi(params["snapshot_interval_seconds"]);
        if (params.count("sqlite_path")) config.sqlitePath = params["sqlite_path"];
        if (params.count("csv_path")) config.csvPath = params["csv_path"];
        if (params.count("influxdb_url")) config.influxdbUrl = params["influxdb_url"];
        if (params.count("influxdb_token")) config.influxdbToken = params["influxdb_token"];
        if (params.count("influxdb_org")) config.influxdbOrg = params["influxdb_org"];
        if (params.count("influxdb_bucket")) config.influxdbBucket = params["influxdb_bucket"];

        if (StatsPersistence::getInstance().updateConfig(config)) {
            res.setJson("{\"success\":true}");
        } else {
            res.status = HttpStatus::INTERNAL_SERVER_ERROR;
            res.setJson("{\"success\":false,\"error\":\"Failed to update config\"}");
        }
    });

    LOG_INFO("Persistence API routes registered");
}

} // namespace hcs
