#include "history_persister.h"
#include "stats_collector.h"
#include "logger.h"
#include <iostream>
#include <fstream>
#include <ctime>
#include <cstdio>
#include <cstring>
#include <sstream>
#include <vector>

namespace hcs {

static void ensureDirectoryExists(const std::string& path) {
    std::string dir;
    for (size_t i = 0; i < path.size(); ++i) {
        dir += path[i];
        if (path[i] == '/' && dir.size() > 1) {
            mkdir(dir.c_str(), 0755);
        }
    }
    if (!dir.empty()) {
        mkdir(dir.c_str(), 0755);
    }
}

// ==================== CsvStorage ====================

CsvStorage::~CsvStorage() {
    shutdown();
}

bool CsvStorage::init(const PersisterConfig& config) {
    std::lock_guard<std::mutex> lock(writeMutex_);

    ensureDirectoryExists(config.dataDir + "/");
    filePath_ = config.dataDir + "/" + config.csvFilename;

    bool fileExists = false;
    {
        struct stat st;
        fileExists = (stat(filePath_.c_str(), &st) == 0);
    }

    fileStream_.open(filePath_, std::ios::app);
    if (!fileStream_.is_open()) {
        LOG_ERROR("Failed to open CSV file: %s", filePath_.c_str());
        return false;
    }

    if (!fileExists) {
        writeHeader();
    }

    initialized_ = true;
    LOG_INFO("CSV storage initialized at: %s", filePath_.c_str());
    return true;
}

bool CsvStorage::writeHeader() {
    if (!fileStream_.is_open()) return false;
    fileStream_ << "timestamp,qps,connections,queue_size,active_threads,avg_response_ms,success_rate,total_requests,memory_used\n";
    fileStream_.flush();
    return true;
}

std::string CsvStorage::formatPoint(const HistoryPoint& point) {
    std::ostringstream ss;
    ss << point.timestamp << ","
       << std::fixed << std::setprecision(2) << point.qps << ","
       << point.connections << ","
       << point.queueSize << ","
       << point.activeThreads << ","
       << std::fixed << std::setprecision(2) << point.avgResponseMs << ","
       << std::fixed << std::setprecision(2) << point.successRate << ","
       << point.totalRequests << ","
       << point.memoryUsed;
    return ss.str();
}

bool CsvStorage::writePoint(const HistoryPoint& point) {
    std::lock_guard<std::mutex> lock(writeMutex_);
    if (!initialized_ || !fileStream_.is_open()) return false;

    fileStream_ << formatPoint(point) << "\n";
    fileStream_.flush();
    return true;
}

HistoryPoint CsvStorage::parseLine(const std::string& line) {
    HistoryPoint point{};
    std::memset(&point, 0, sizeof(point));
    std::istringstream ss(line);
    std::string token;

    if (std::getline(ss, token, ',')) point.timestamp = std::strtoll(token.c_str(), nullptr, 10);
    if (std::getline(ss, token, ',')) point.qps = std::strtod(token.c_str(), nullptr);
    if (std::getline(ss, token, ',')) point.connections = std::strtoll(token.c_str(), nullptr, 10);
    if (std::getline(ss, token, ',')) point.queueSize = std::strtoll(token.c_str(), nullptr, 10);
    if (std::getline(ss, token, ',')) point.activeThreads = std::strtoll(token.c_str(), nullptr, 10);
    if (std::getline(ss, token, ',')) point.avgResponseMs = std::strtod(token.c_str(), nullptr);
    if (std::getline(ss, token, ',')) point.successRate = std::strtod(token.c_str(), nullptr);
    if (std::getline(ss, token, ',')) point.totalRequests = std::strtoll(token.c_str(), nullptr, 10);
    if (std::getline(ss, token, ',')) point.memoryUsed = std::strtoll(token.c_str(), nullptr, 10);

    return point;
}

HistoryQueryResult CsvStorage::queryRange(int64_t startTime, int64_t endTime) {
    HistoryQueryResult result;
    result.startTime = startTime;
    result.endTime = endTime;

    std::ifstream readFile(filePath_);
    if (!readFile.is_open()) {
        return result;
    }

    std::string line;
    std::getline(readFile, line);

    while (std::getline(readFile, line)) {
        if (line.empty()) continue;
        try {
            auto point = parseLine(line);
            if (point.timestamp >= startTime && point.timestamp <= endTime) {
                result.points.push_back(point);
            }
        } catch (...) {
            continue;
        }
    }

    result.pointCount = result.points.size();
    return result;
}

bool CsvStorage::cleanupOldData(int retentionDays) {
    std::lock_guard<std::mutex> lock(writeMutex_);

    int64_t cutoffTime = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()
    ).count() - (int64_t)retentionDays * 24 * 60 * 60;

    std::vector<HistoryPoint> retainedPoints;
    {
        std::ifstream readFile(filePath_);
        if (!readFile.is_open()) return false;

        std::string line;
        std::getline(readFile, line);

        while (std::getline(readFile, line)) {
            if (line.empty()) continue;
            try {
                auto point = parseLine(line);
                if (point.timestamp >= cutoffTime) {
                    retainedPoints.push_back(point);
                }
            } catch (...) {
                continue;
            }
        }
    }

    fileStream_.close();
    {
        std::ofstream writeFile(filePath_, std::ios::trunc);
        if (!writeFile.is_open()) {
            fileStream_.open(filePath_, std::ios::app);
            return false;
        }

        writeFile << "timestamp,qps,connections,queue_size,active_threads,avg_response_ms,success_rate,total_requests,memory_used\n";
        for (const auto& p : retainedPoints) {
            writeFile << formatPoint(p) << "\n";
        }
    }

    fileStream_.open(filePath_, std::ios::app);
    LOG_INFO("CSV cleanup: retained %zu points", retainedPoints.size());
    return true;
}

void CsvStorage::shutdown() {
    std::lock_guard<std::mutex> lock(writeMutex_);
    if (fileStream_.is_open()) {
        fileStream_.flush();
        fileStream_.close();
    }
    initialized_ = false;
}

// ==================== SqliteStorage ====================

#ifdef HAVE_SQLITE3

SqliteStorage::~SqliteStorage() {
    shutdown();
}

bool SqliteStorage::init(const PersisterConfig& config) {
    std::lock_guard<std::mutex> lock(writeMutex_);

    ensureDirectoryExists(config.dataDir + "/");
    dbPath_ = config.sqliteDbPath;

    if (sqlite3_open(dbPath_.c_str(), &db_) != SQLITE_OK) {
        LOG_ERROR("Failed to open SQLite database: %s - %s", dbPath_.c_str(), sqlite3_errmsg(db_));
        if (db_) sqlite3_close(db_);
        db_ = nullptr;
        return false;
    }

    if (!createTable()) {
        LOG_ERROR("Failed to create SQLite table");
        sqlite3_close(db_);
        db_ = nullptr;
        return false;
    }

    if (!prepareStatements()) {
        LOG_ERROR("Failed to prepare SQLite statements");
        sqlite3_close(db_);
        db_ = nullptr;
        return false;
    }

    char* errMsg = nullptr;
    std::string pragma = "PRAGMA journal_mode=WAL; PRAGMA synchronous=NORMAL;";
    sqlite3_exec(db_, pragma.c_str(), nullptr, nullptr, &errMsg);
    if (errMsg) sqlite3_free(errMsg);

    initialized_ = true;
    LOG_INFO("SQLite storage initialized at: %s", dbPath_.c_str());
    return true;
}

bool SqliteStorage::createTable() {
    const char* sql =
        "CREATE TABLE IF NOT EXISTS stats_history ("
        "  timestamp INTEGER PRIMARY KEY,"
        "  qps REAL NOT NULL,"
        "  connections INTEGER NOT NULL,"
        "  queue_size INTEGER NOT NULL,"
        "  active_threads INTEGER NOT NULL,"
        "  avg_response_ms REAL NOT NULL,"
        "  success_rate REAL NOT NULL,"
        "  total_requests INTEGER NOT NULL,"
        "  memory_used INTEGER NOT NULL"
        ");"
        "CREATE INDEX IF NOT EXISTS idx_timestamp ON stats_history(timestamp);";

    char* errMsg = nullptr;
    int rc = sqlite3_exec(db_, sql, nullptr, nullptr, &errMsg);
    if (rc != SQLITE_OK) {
        LOG_ERROR("SQLite create table error: %s", errMsg ? errMsg : "unknown");
        if (errMsg) sqlite3_free(errMsg);
        return false;
    }
    return true;
}

bool SqliteStorage::prepareStatements() {
    const char* sql =
        "INSERT OR REPLACE INTO stats_history "
        "(timestamp, qps, connections, queue_size, active_threads, avg_response_ms, success_rate, total_requests, memory_used) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?);";

    if (sqlite3_prepare_v2(db_, sql, -1, &insertStmt_, nullptr) != SQLITE_OK) {
        LOG_ERROR("SQLite prepare insert error: %s", sqlite3_errmsg(db_));
        return false;
    }
    return true;
}

bool SqliteStorage::writePoint(const HistoryPoint& point) {
    std::lock_guard<std::mutex> lock(writeMutex_);
    if (!initialized_ || !db_ || !insertStmt_) return false;

    sqlite3_reset(insertStmt_);
    sqlite3_clear_bindings(insertStmt_);

    sqlite3_bind_int64(insertStmt_, 1, point.timestamp);
    sqlite3_bind_double(insertStmt_, 2, point.qps);
    sqlite3_bind_int64(insertStmt_, 3, point.connections);
    sqlite3_bind_int64(insertStmt_, 4, point.queueSize);
    sqlite3_bind_int64(insertStmt_, 5, point.activeThreads);
    sqlite3_bind_double(insertStmt_, 6, point.avgResponseMs);
    sqlite3_bind_double(insertStmt_, 7, point.successRate);
    sqlite3_bind_int64(insertStmt_, 8, point.totalRequests);
    sqlite3_bind_int64(insertStmt_, 9, point.memoryUsed);

    int rc = sqlite3_step(insertStmt_);
    if (rc != SQLITE_DONE && rc != SQLITE_ROW) {
        LOG_ERROR("SQLite insert error: %s", sqlite3_errmsg(db_));
        return false;
    }
    return true;
}

HistoryQueryResult SqliteStorage::queryRange(int64_t startTime, int64_t endTime) {
    HistoryQueryResult result;
    result.startTime = startTime;
    result.endTime = endTime;

    std::lock_guard<std::mutex> lock(writeMutex_);
    if (!initialized_ || !db_) return result;

    const char* sql =
        "SELECT timestamp, qps, connections, queue_size, active_threads, avg_response_ms, success_rate, total_requests, memory_used "
        "FROM stats_history WHERE timestamp >= ? AND timestamp <= ? ORDER BY timestamp ASC;";

    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        LOG_ERROR("SQLite prepare query error: %s", sqlite3_errmsg(db_));
        return result;
    }

    sqlite3_bind_int64(stmt, 1, startTime);
    sqlite3_bind_int64(stmt, 2, endTime);

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        HistoryPoint p{};
        p.timestamp = sqlite3_column_int64(stmt, 0);
        p.qps = sqlite3_column_double(stmt, 1);
        p.connections = sqlite3_column_int64(stmt, 2);
        p.queueSize = sqlite3_column_int64(stmt, 3);
        p.activeThreads = sqlite3_column_int64(stmt, 4);
        p.avgResponseMs = sqlite3_column_double(stmt, 5);
        p.successRate = sqlite3_column_double(stmt, 6);
        p.totalRequests = sqlite3_column_int64(stmt, 7);
        p.memoryUsed = sqlite3_column_int64(stmt, 8);
        result.points.push_back(p);
    }

    sqlite3_finalize(stmt);
    result.pointCount = result.points.size();
    return result;
}

bool SqliteStorage::cleanupOldData(int retentionDays) {
    std::lock_guard<std::mutex> lock(writeMutex_);
    if (!initialized_ || !db_) return false;

    int64_t cutoffTime = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()
    ).count() - (int64_t)retentionDays * 24 * 60 * 60;

    const char* sql = "DELETE FROM stats_history WHERE timestamp < ?;";
    sqlite3_stmt* stmt = nullptr;

    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        return false;
    }

    sqlite3_bind_int64(stmt, 1, cutoffTime);
    int rc = sqlite3_step(stmt);
    int changes = sqlite3_changes(db_);
    sqlite3_finalize(stmt);

    if (rc == SQLITE_DONE) {
        LOG_INFO("SQLite cleanup: removed %d old points", changes);
        return true;
    }
    return false;
}

void SqliteStorage::shutdown() {
    std::lock_guard<std::mutex> lock(writeMutex_);
    if (insertStmt_) {
        sqlite3_finalize(insertStmt_);
        insertStmt_ = nullptr;
    }
    if (db_) {
        sqlite3_close(db_);
        db_ = nullptr;
    }
    initialized_ = false;
}

#endif // HAVE_SQLITE3

// ==================== InfluxdbStorage ====================

InfluxdbStorage::~InfluxdbStorage() {
    shutdown();
}

bool InfluxdbStorage::init(const PersisterConfig& config) {
    std::lock_guard<std::mutex> lock(writeMutex_);
    config_ = config;

#ifdef HAVE_CURL
    curl_global_init(CURL_GLOBAL_ALL);
    curl_ = curl_easy_init();
    if (!curl_) {
        LOG_ERROR("Failed to initialize CURL for InfluxDB");
        return false;
    }
#else
    parseUrl(config.influxUrl);
#endif

    initialized_ = true;
    LOG_INFO("InfluxDB storage configured for %s", config.influxUrl.c_str());
    return true;
}

std::string InfluxdbStorage::buildLineProtocol(const HistoryPoint& point) {
    std::ostringstream ss;
    ss << "server_stats,host=server01 "
       << "qps=" << std::fixed << std::setprecision(2) << point.qps
       << ",connections=" << point.connections
       << ",queue_size=" << point.queueSize
       << ",active_threads=" << point.activeThreads
       << ",avg_response_ms=" << std::fixed << std::setprecision(2) << point.avgResponseMs
       << ",success_rate=" << std::fixed << std::setprecision(2) << point.successRate
       << ",total_requests=" << point.totalRequests
       << ",memory_used=" << point.memoryUsed
       << " " << point.timestamp << "000000000";
    return ss.str();
}

std::string InfluxdbStorage::buildFluxQuery(int64_t startTime, int64_t endTime) {
    std::ostringstream flux;
    flux << "from(bucket: \"" << config_.influxBucket << "\")"
         << "|> range(start: " << startTime << ", stop: " << endTime << ")"
         << "|> filter(fn: (r) => r._measurement == \"server_stats\")"
         << "|> pivot(rowKey:[\"_time\"], columnKey: [\"_field\"], valueColumn: \"_value\")"
         << "|> keep(columns: [\"_time\", \"qps\", \"connections\", \"queue_size\", \"active_threads\", \"avg_response_ms\", \"success_rate\", \"total_requests\", \"memory_used\"])";
    return flux.str();
}

#ifdef HAVE_CURL
static size_t writeCallback(void* contents, size_t size, size_t nmemb, std::string* s) {
    size_t newLength = size * nmemb;
    try {
        s->append((char*)contents, newLength);
    } catch (std::bad_alloc&) {
        return 0;
    }
    return newLength;
}
#endif

bool InfluxdbStorage::writeData(const std::string& body) {
#ifdef HAVE_CURL
    if (!curl_) return false;

    std::ostringstream url;
    url << config_.influxUrl << "/api/v2/write?org=" << config_.influxOrg
        << "&bucket=" << config_.influxBucket << "&precision=ns";

    struct curl_slist* headers = nullptr;
    if (!config_.influxToken.empty()) {
        std::string auth = "Authorization: Token " + config_.influxToken;
        headers = curl_slist_append(headers, auth.c_str());
    }
    headers = curl_slist_append(headers, "Content-Type: text/plain; charset=utf-8");

    curl_easy_setopt(curl_, CURLOPT_URL, url.str().c_str());
    curl_easy_setopt(curl_, CURLOPT_POST, 1L);
    curl_easy_setopt(curl_, CURLOPT_POSTFIELDS, body.c_str());
    curl_easy_setopt(curl_, CURLOPT_POSTFIELDSIZE, (long)body.size());
    curl_easy_setopt(curl_, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl_, CURLOPT_TIMEOUT, 5L);
    curl_easy_setopt(curl_, CURLOPT_WRITEFUNCTION, writeCallback);

    std::string response;
    curl_easy_setopt(curl_, CURLOPT_WRITEDATA, &response);

    CURLcode res = curl_easy_perform(curl_);
    curl_slist_free_all(headers);

    long httpCode = 0;
    curl_easy_getinfo(curl_, CURLINFO_RESPONSE_CODE, &httpCode);

    return (res == CURLE_OK && (httpCode == 200 || httpCode == 204));
#else
    std::ostringstream path;
    path << "/api/v2/write?org=" << config_.influxOrg
         << "&bucket=" << config_.influxBucket << "&precision=ns";
    std::string resp = httpRequest("POST", path.str(), body);
    return (resp.find("HTTP/1.1 204") != std::string::npos || resp.find("HTTP/1.1 200") != std::string::npos);
#endif
}

std::string InfluxdbStorage::queryData(const std::string& fluxQuery) {
#ifdef HAVE_CURL
    if (!curl_) return "";

    std::ostringstream url;
    url << config_.influxUrl << "/api/v2/query?org=" << config_.influxOrg;

    std::string body = fluxQuery;

    struct curl_slist* headers = nullptr;
    headers = curl_slist_append(headers, "Content-Type: application/vnd.flux");
    headers = curl_slist_append(headers, "Accept: text/csv");
    if (!config_.influxToken.empty()) {
        std::string auth = "Authorization: Token " + config_.influxToken;
        headers = curl_slist_append(headers, auth.c_str());
    }

    curl_easy_reset(curl_);
    curl_easy_setopt(curl_, CURLOPT_URL, url.str().c_str());
    curl_easy_setopt(curl_, CURLOPT_POST, 1L);
    curl_easy_setopt(curl_, CURLOPT_POSTFIELDS, body.c_str());
    curl_easy_setopt(curl_, CURLOPT_POSTFIELDSIZE, (long)body.size());
    curl_easy_setopt(curl_, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl_, CURLOPT_TIMEOUT, 10L);
    curl_easy_setopt(curl_, CURLOPT_WRITEFUNCTION, writeCallback);

    std::string response;
    curl_easy_setopt(curl_, CURLOPT_WRITEDATA, &response);

    CURLcode res = curl_easy_perform(curl_);
    curl_slist_free_all(headers);

    if (res != CURLE_OK) {
        LOG_ERROR("InfluxDB query failed: %s", curl_easy_strerror(res));
        return "";
    }
    return response;
#else
    std::ostringstream path;
    path << "/api/v2/query?org=" << config_.influxOrg;
    return httpRequest("POST", path.str(), fluxQuery);
#endif
}

HistoryQueryResult InfluxdbStorage::parseQueryResponse(const std::string& response, int64_t startTime, int64_t endTime) {
    HistoryQueryResult result;
    result.startTime = startTime;
    result.endTime = endTime;

    if (response.empty()) return result;

    std::istringstream ss(response);
    std::string line;

    std::vector<std::string> headers;
    if (!std::getline(ss, line)) return result;
    {
        std::istringstream hdr(line);
        std::string col;
        while (std::getline(hdr, col, ',')) {
            headers.push_back(col);
        }
    }

    while (std::getline(ss, line)) {
        if (line.empty()) continue;

        std::vector<std::string> values;
        std::istringstream row(line);
        std::string val;
        while (std::getline(row, val, ',')) {
            values.push_back(val);
        }

        if (values.size() < 9) continue;

        HistoryPoint p{};
        std::memset(&p, 0, sizeof(p));

        for (size_t i = 0; i < headers.size() && i < values.size(); ++i) {
            const std::string& h = headers[i];
            const std::string& v = values[i];
            if (v.empty()) continue;

            try {
                if (h == "_time" || h == "time") {
                    size_t dot = v.find('.');
                    std::string tsStr = (dot != std::string::npos) ? v.substr(0, dot) : v.substr(0, 10);
                    p.timestamp = std::strtoll(tsStr.c_str(), nullptr, 10);
                } else if (h == "qps") p.qps = std::strtod(v.c_str(), nullptr);
                else if (h == "connections") p.connections = std::strtoll(v.c_str(), nullptr, 10);
                else if (h == "queue_size") p.queueSize = std::strtoll(v.c_str(), nullptr, 10);
                else if (h == "active_threads") p.activeThreads = std::strtoll(v.c_str(), nullptr, 10);
                else if (h == "avg_response_ms") p.avgResponseMs = std::strtod(v.c_str(), nullptr);
                else if (h == "success_rate") p.successRate = std::strtod(v.c_str(), nullptr);
                else if (h == "total_requests") p.totalRequests = std::strtoll(v.c_str(), nullptr, 10);
                else if (h == "memory_used") p.memoryUsed = std::strtoll(v.c_str(), nullptr, 10);
            } catch (...) {
                continue;
            }
        }

        if (p.timestamp > 0) {
            result.points.push_back(p);
        }
    }

    result.pointCount = result.points.size();
    return result;
}

bool InfluxdbStorage::writePoint(const HistoryPoint& point) {
    std::lock_guard<std::mutex> lock(writeMutex_);
    if (!initialized_) return false;
    return writeData(buildLineProtocol(point));
}

HistoryQueryResult InfluxdbStorage::queryRange(int64_t startTime, int64_t endTime) {
    std::lock_guard<std::mutex> lock(writeMutex_);
    if (!initialized_) {
        HistoryQueryResult r{};
        r.startTime = startTime;
        r.endTime = endTime;
        return r;
    }

    std::string flux = buildFluxQuery(startTime, endTime);
    std::string response = queryData(flux);
    return parseQueryResponse(response, startTime, endTime);
}

bool InfluxdbStorage::cleanupOldData(int) { return true; }

void InfluxdbStorage::shutdown() {
    std::lock_guard<std::mutex> lock(writeMutex_);
#ifdef HAVE_CURL
    if (curl_) {
        curl_easy_cleanup(curl_);
        curl_ = nullptr;
    }
    curl_global_cleanup();
#else
    if (sockFd_ >= 0) {
        close(sockFd_);
        sockFd_ = -1;
    }
#endif
    initialized_ = false;
}

#ifndef HAVE_CURL
void InfluxdbStorage::parseUrl(const std::string& url) {
    std::string u = url;
    size_t protoEnd = u.find("://");
    if (protoEnd != std::string::npos) u = u.substr(protoEnd + 3);
    size_t pathStart = u.find('/');
    std::string hostPort = (pathStart != std::string::npos) ? u.substr(0, pathStart) : u;
    size_t colonPos = hostPort.find(':');
    if (colonPos != std::string::npos) {
        host_ = hostPort.substr(0, colonPos);
        port_ = std::atoi(hostPort.substr(colonPos + 1).c_str());
    } else {
        host_ = hostPort;
        port_ = 8086;
    }
}

std::string InfluxdbStorage::httpRequest(const std::string& method, const std::string& path, const std::string& body) {
    std::string response;
    int sockfd = socket(AF_INET, SOCK_STREAM, 0);
    if (sockfd < 0) return response;

    struct timeval tv;
    tv.tv_sec = 5;
    tv.tv_usec = 0;
    setsockopt(sockfd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(sockfd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    struct sockaddr_in serv_addr;
    std::memset(&serv_addr, 0, sizeof(serv_addr));
    serv_addr.sin_family = AF_INET;
    serv_addr.sin_port = htons(port_);

    if (inet_pton(AF_INET, host_.c_str(), &serv_addr.sin_addr) <= 0) {
        struct hostent* he = gethostbyname(host_.c_str());
        if (!he) { close(sockfd); return response; }
        std::memcpy(&serv_addr.sin_addr, he->h_addr_list[0], he->h_length);
    }

    if (connect(sockfd, (struct sockaddr*)&serv_addr, sizeof(serv_addr)) < 0) {
        close(sockfd); return response;
    }

    std::ostringstream req;
    req << method << " " << path << " HTTP/1.1\r\n"
        << "Host: " << host_ << ":" << port_ << "\r\n";

    if (!config_.influxToken.empty()) {
        req << "Authorization: Token " << config_.influxToken << "\r\n";
    }

    if (path.find("/api/v2/query") != std::string::npos) {
        req << "Content-Type: application/vnd.flux\r\nAccept: text/csv\r\n";
    } else {
        req << "Content-Type: text/plain\r\n";
    }

    req << "Content-Length: " << body.size() << "\r\nConnection: close\r\n\r\n" << body;

    std::string reqStr = req.str();
    if (send(sockfd, reqStr.c_str(), reqStr.size(), 0) < 0) {
        close(sockfd); return response;
    }

    char buf[16384];
    ssize_t n;
    while ((n = recv(sockfd, buf, sizeof(buf) - 1, 0)) > 0) {
        buf[n] = 0;
        response.append(buf, n);
    }
    close(sockfd);
    return response;
}
#endif

// ==================== HistoryPersister ====================

HistoryPersister& HistoryPersister::getInstance() {
    static HistoryPersister instance;
    return instance;
}

HistoryPersister::HistoryPersister() = default;

std::unique_ptr<HistoryStorage> HistoryPersister::createStorage(StorageBackend backend) {
    switch (backend) {
        case StorageBackend::CSV:
            return std::make_unique<CsvStorage>();
        case StorageBackend::SQLITE:
#ifdef HAVE_SQLITE3
            return std::make_unique<SqliteStorage>();
#else
            LOG_WARN("SQLite support not compiled in, falling back to CSV. Install libsqlite3-dev to enable.");
            return std::make_unique<CsvStorage>();
#endif
        case StorageBackend::INFLUXDB:
            return std::make_unique<InfluxdbStorage>();
        default:
            return nullptr;
    }
}

void HistoryPersister::init(const PersisterConfig& config) {
    std::lock_guard<std::mutex> lock(mutex_);
    config_ = config;

    LOG_INFO("Initializing HistoryPersister with backend: %d", static_cast<int>(config_.backend));

    storage_ = createStorage(config.backend);
    if (storage_) {
        if (!storage_->init(config)) {
            LOG_WARN("Failed to initialize selected storage backend, falling back to CSV...");
            storage_ = std::make_unique<CsvStorage>();
            if (!storage_->init(config)) {
                LOG_ERROR("Failed to initialize CSV fallback storage - history persistence DISABLED");
                storage_.reset();
                return;
            }
        }
    }

    lastCleanup_ = std::chrono::system_clock::now();
    LOG_INFO("HistoryPersister initialized successfully - retention: %dd, interval: %ds",
             config.retentionDays, config.snapshotIntervalSeconds);
}

void HistoryPersister::start() {
    if (!storage_) {
        LOG_WARN("HistoryPersister not started: no storage backend available");
        return;
    }

    bool expected = false;
    if (!running_.compare_exchange_strong(expected, true)) {
        LOG_WARN("HistoryPersister already running");
        return;
    }

    snapshotThread_ = std::thread([this]() {
        snapshotLoop();
    });

    LOG_INFO("HistoryPersister snapshot thread started successfully");
}

void HistoryPersister::stop() {
    bool expected = true;
    if (!running_.compare_exchange_strong(expected, false)) {
        return;
    }

    LOG_INFO("Stopping HistoryPersister...");

    if (snapshotThread_.joinable()) {
        snapshotThread_.join();
    }

    flush();

    if (storage_) {
        storage_->shutdown();
    }

    LOG_INFO("HistoryPersister stopped");
}

void HistoryPersister::flush() {
    std::lock_guard<std::mutex> lock(mutex_);
}

HistoryPoint HistoryPersister::collectCurrentStats() {
    HistoryPoint point{};
    std::memset(&point, 0, sizeof(point));

    auto now = std::chrono::system_clock::now();
    point.timestamp = std::chrono::duration_cast<std::chrono::seconds>(
        now.time_since_epoch()
    ).count();

    try {
        auto& statsCollector = StatsCollector::getInstance();
        auto stats = statsCollector.getStats();

        point.qps = stats.qps;
        point.connections = stats.connections.currentConnections;
        point.queueSize = stats.threadPool.queueSize;
        point.activeThreads = stats.threadPool.busyThreads;
        point.avgResponseMs = stats.avgResponseMs;
        point.successRate = stats.successRate;
        point.totalRequests = stats.totalRequests;

        int64_t totalMem = 0;
        for (const auto& pool : stats.memoryPools) {
            totalMem += pool.usedMemory;
        }
        point.memoryUsed = totalMem;
    } catch (const std::exception& e) {
        LOG_ERROR("Error collecting stats: %s", e.what());
    }

    return point;
}

void HistoryPersister::snapshotLoop() {
    LOG_INFO("History snapshot loop running");
    while (running_.load()) {
        auto start = std::chrono::steady_clock::now();

        try {
            auto point = collectCurrentStats();

            std::lock_guard<std::mutex> lock(mutex_);
            if (storage_) {
                storage_->writePoint(point);
            }

            if (snapshotCallback_) {
                snapshotCallback_(point);
            }

            performCleanupIfNeeded();
        } catch (const std::exception& e) {
            LOG_ERROR("Error in history snapshot: %s", e.what());
        }

        auto elapsed = std::chrono::steady_clock::now() - start;
        auto sleepTime = std::chrono::seconds(config_.snapshotIntervalSeconds) - elapsed;

        if (sleepTime > std::chrono::seconds(0)) {
            std::this_thread::sleep_for(sleepTime);
        }
    }
}

void HistoryPersister::performCleanupIfNeeded() {
    auto now = std::chrono::system_clock::now();
    auto hoursSinceCleanup = std::chrono::duration_cast<std::chrono::hours>(
        now - lastCleanup_
    ).count();

    if (hoursSinceCleanup >= 1) {
        if (storage_) {
            try {
                storage_->cleanupOldData(config_.retentionDays);
            } catch (...) {
                LOG_WARN("Exception during history cleanup");
            }
        }
        lastCleanup_ = now;
    }
}

HistoryQueryResult HistoryPersister::queryHistory(int64_t startTime, int64_t endTime) {
    std::lock_guard<std::mutex> lock(mutex_);

    HistoryQueryResult result;
    result.startTime = startTime;
    result.endTime = endTime;

    if (!storage_) {
        return result;
    }

    return storage_->queryRange(startTime, endTime);
}

void HistoryPersister::onSnapshotTaken(std::function<void(const HistoryPoint&)> callback) {
    std::lock_guard<std::mutex> lock(mutex_);
    snapshotCallback_ = callback;
}

// ==================== API Routes ====================

void registerHistoryRoutes(HttpHandler& handler) {
    handler.get("/api/history", [](const HttpRequest& req, HttpResponse& res) {
        int64_t now = std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::system_clock::now().time_since_epoch()
        ).count();

        int64_t startTime = 0;
        int64_t endTime = now;

        std::string range = req.getParam("range");
        if (!range.empty()) {
            if (range == "1h") startTime = now - 3600;
            else if (range == "6h") startTime = now - 6 * 3600;
            else if (range == "24h") startTime = now - 24 * 3600;
            else if (range == "7d") startTime = now - 7 * 24 * 3600;
        }

        std::string startParam = req.getParam("start");
        std::string endParam = req.getParam("end");
        if (!startParam.empty()) {
            try { startTime = std::strtoll(startParam.c_str(), nullptr, 10); } catch (...) {}
        }
        if (!endParam.empty()) {
            try { endTime = std::strtoll(endParam.c_str(), nullptr, 10); } catch (...) {}
        }

        if (startTime == 0) {
            startTime = now - 3600;
        }

        auto result = HistoryPersister::getInstance().queryHistory(startTime, endTime);

        std::ostringstream pointsArr;
        pointsArr << "[";
        for (size_t i = 0; i < result.points.size(); ++i) {
            if (i > 0) pointsArr << ",";
            const auto& p = result.points[i];
            pointsArr << "{"
                      << "\"timestamp\":" << p.timestamp << ","
                      << "\"qps\":" << std::fixed << std::setprecision(2) << p.qps << ","
                      << "\"connections\":" << p.connections << ","
                      << "\"queue_size\":" << p.queueSize << ","
                      << "\"active_threads\":" << p.activeThreads << ","
                      << "\"avg_response_ms\":" << std::fixed << std::setprecision(2) << p.avgResponseMs << ","
                      << "\"success_rate\":" << std::fixed << std::setprecision(2) << p.successRate << ","
                      << "\"total_requests\":" << p.totalRequests << ","
                      << "\"memory_used\":" << p.memoryUsed
                      << "}";
        }
        pointsArr << "]";

        JsonBuilder json;
        json.add("start_time", startTime)
            .add("end_time", endTime)
            .add("point_count", static_cast<int64_t>(result.pointCount))
            .addArray("points", pointsArr.str());

        res.setJson(json.build());
    });

    handler.get("/api/history/config", [](const HttpRequest&, HttpResponse& res) {
        auto& persister = HistoryPersister::getInstance();
        const auto& config = persister.getConfig();

        std::string backendStr = "none";
        switch (config.backend) {
            case StorageBackend::CSV: backendStr = "csv"; break;
            case StorageBackend::SQLITE: backendStr = "sqlite"; break;
            case StorageBackend::INFLUXDB: backendStr = "influxdb"; break;
            default: break;
        }

        JsonBuilder json;
        json.add("enabled", persister.isEnabled())
            .add("backend", backendStr)
            .add("retention_days", config.retentionDays)
            .add("snapshot_interval_seconds", config.snapshotIntervalSeconds);

        res.setJson(json.build());
    });

    LOG_INFO("History API routes registered");
}

} // namespace hcs
