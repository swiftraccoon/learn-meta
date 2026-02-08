#include "DatabaseConnection.h"
#include <chrono>
#include <sstream>
#include <random>
#include <iomanip>
#include <atomic>
#include <glog/logging.h>

namespace radio::cpp2 {

DatabaseConnection::DatabaseConnection(const std::string& connectionString)
    : connectionString_(connectionString), connection_(nullptr) {
}

DatabaseConnection::~DatabaseConnection() {
    disconnect();
}

bool DatabaseConnection::connect() {
    if (connection_) {
        disconnect();
    }

    connection_ = PQconnectdb(connectionString_.c_str());

    if (PQstatus(connection_) != CONNECTION_OK) {
        LOG(ERROR) << "Failed to connect to database: " << PQerrorMessage(connection_);
        PQfinish(connection_);
        connection_ = nullptr;
        return false;
    }

    LOG(INFO) << "Connected to PostgreSQL database";
    return true;
}

void DatabaseConnection::disconnect() {
    if (connection_) {
        PQfinish(connection_);
        connection_ = nullptr;
    }
}

bool DatabaseConnection::isConnected() const {
    return connection_ && PQstatus(connection_) == CONNECTION_OK;
}

std::string DatabaseConnection::getError() const {
    if (connection_) {
        return std::string(PQerrorMessage(connection_));
    }
    return "No connection";
}

std::string DatabaseConnection::storeCall(const RadioCall& call) {
    if (!isConnected()) {
        throw std::runtime_error("Database not connected");
    }

    // Check for duplicate call (like in Go implementation)
    if (call.talkgroup_ref() && *call.talkgroup_ref() > 0) {
        std::ostringstream duplicateQuery;
        duplicateQuery << "SELECT id FROM radio_calls WHERE "
                      << "system_id = '" << escapeString(*call.systemId_ref()) << "' AND "
                      << "timestamp = to_timestamp(" << *call.timestamp_ref() << ") AND "
                      << "talkgroup = " << *call.talkgroup_ref();

        PGresult* result = executeQueryWithResult(duplicateQuery.str());
        if (result && PQntuples(result) > 0) {
            PQclear(result);
            throw std::runtime_error("Duplicate call rejected");
        }
        if (result) PQclear(result);
    }

    // Generate a unique call ID (use database RETURNING to get actual ID)
    std::string callId;

    // Insert the call (porting from Go process.go logic)
    std::ostringstream insertQuery;
    insertQuery << "INSERT INTO radio_calls ("
                << "api_key, system_id, timestamp, processed, processing_time";

    // Add optional fields if present
    if (call.talkgroup_ref()) insertQuery << ", talkgroup";
    if (call.frequency_ref()) insertQuery << ", frequency";
    if (call.source_ref()) insertQuery << ", source";
    if (call.systemLabel_ref()) insertQuery << ", system_label";
    if (call.talkgroupLabel_ref()) insertQuery << ", talkgroup_label";
    if (call.talkgroupGroup_ref()) insertQuery << ", talkgroup_group";
    if (call.talkgroupTag_ref()) insertQuery << ", talkgroup_tag";
    if (call.talkerAlias_ref()) insertQuery << ", talker_alias";
    if (call.patches_ref()) insertQuery << ", patches";
    if (call.audioPath_ref()) insertQuery << ", audio_path";
    if (call.audioFilename_ref()) insertQuery << ", audio_filename";
    if (call.audioContentType_ref()) insertQuery << ", audio_content_type";
    if (call.audioSize_ref()) insertQuery << ", audio_size";
    if (call.uploadIp_ref()) insertQuery << ", upload_ip";
    if (call.testMode_ref()) insertQuery << ", test_mode";

    insertQuery << ") VALUES ("
                << "'" << escapeString(*call.apiKey_ref()) << "', "
                << "'" << escapeString(*call.systemId_ref()) << "', "
                << "to_timestamp(" << *call.timestamp_ref() << "), "
                << "true, "
                << "NOW()";

    // Add optional values
    if (call.talkgroup_ref()) insertQuery << ", " << *call.talkgroup_ref();
    if (call.frequency_ref()) insertQuery << ", " << *call.frequency_ref();
    if (call.source_ref()) insertQuery << ", " << *call.source_ref();
    if (call.systemLabel_ref()) insertQuery << ", '" << escapeString(*call.systemLabel_ref()) << "'";
    if (call.talkgroupLabel_ref()) insertQuery << ", '" << escapeString(*call.talkgroupLabel_ref()) << "'";
    if (call.talkgroupGroup_ref()) insertQuery << ", '" << escapeString(*call.talkgroupGroup_ref()) << "'";
    if (call.talkgroupTag_ref()) insertQuery << ", '" << escapeString(*call.talkgroupTag_ref()) << "'";
    if (call.talkerAlias_ref()) insertQuery << ", '" << escapeString(*call.talkerAlias_ref()) << "'";
    if (call.patches_ref()) insertQuery << ", '" << escapeString(*call.patches_ref()) << "'";
    if (call.audioPath_ref()) insertQuery << ", '" << escapeString(*call.audioPath_ref()) << "'";
    if (call.audioFilename_ref()) insertQuery << ", '" << escapeString(*call.audioFilename_ref()) << "'";
    if (call.audioContentType_ref()) insertQuery << ", '" << escapeString(*call.audioContentType_ref()) << "'";
    if (call.audioSize_ref()) insertQuery << ", " << *call.audioSize_ref();
    if (call.uploadIp_ref()) insertQuery << ", '" << escapeString(*call.uploadIp_ref()) << "'";
    if (call.testMode_ref()) insertQuery << ", " << (*call.testMode_ref() ? "true" : "false");

    insertQuery << ") RETURNING id";

    PGresult* result = executeQueryWithResult(insertQuery.str());
    if (!result || PQresultStatus(result) != PGRES_TUPLES_OK) {
        std::string error = getError();
        if (result) PQclear(result);
        throw std::runtime_error("Failed to insert call: " + error);
    }

    std::string id = PQgetvalue(result, 0, 0);
    PQclear(result);

    // Update statistics (like in Go implementation)
    updateSystemStats(call);
    if (call.talkgroup_ref() && *call.talkgroup_ref() > 0) {
        updateTalkgroupStats(call);
    }

    return id;
}

std::vector<RadioCall> DatabaseConnection::getRecentCalls(int limit) {
    if (!isConnected()) {
        throw std::runtime_error("Database not connected");
    }

    std::ostringstream query;
    query << "SELECT id, api_key, system_id, timestamp, talkgroup, frequency, source, "
          << "system_label, talkgroup_label, talkgroup_group, talkgroup_tag, talker_alias, "
          << "patches, audio_path, audio_filename, audio_content_type, audio_size, "
          << "upload_ip, test_mode FROM radio_calls ORDER BY id DESC LIMIT " << limit;

    PGresult* result = executeQueryWithResult(query.str());
    if (!result || PQresultStatus(result) != PGRES_TUPLES_OK) {
        std::string error = getError();
        if (result) PQclear(result);
        throw std::runtime_error("Failed to query recent calls: " + error);
    }

    std::vector<RadioCall> calls;
    int nrows = PQntuples(result);
    for (int i = 0; i < nrows; i++) {
        calls.push_back(resultToRadioCall(result, i));
    }

    PQclear(result);
    return calls;
}

std::vector<RadioCall> DatabaseConnection::queryCalls(const CallQuery& query) {
    // For now, implement basic functionality - can be expanded later
    return getRecentCalls(query.limit_ref() ? *query.limit_ref() : 100);
}

std::unique_ptr<RadioCall> DatabaseConnection::getCall(const std::string& callId) {
    if (!isConnected()) {
        throw std::runtime_error("Database not connected");
    }

    std::ostringstream query;
    query << "SELECT id, api_key, system_id, timestamp, talkgroup, frequency, source, "
          << "system_label, talkgroup_label, talkgroup_group, talkgroup_tag, talker_alias, "
          << "patches, audio_path, audio_filename, audio_content_type, audio_size, "
          << "upload_ip, test_mode FROM radio_calls WHERE id = " << callId;

    PGresult* result = executeQueryWithResult(query.str());
    if (!result || PQresultStatus(result) != PGRES_TUPLES_OK) {
        std::string error = getError();
        if (result) PQclear(result);
        throw std::runtime_error("Failed to query call: " + error);
    }

    if (PQntuples(result) == 0) {
        PQclear(result);
        return nullptr;
    }

    auto call = std::make_unique<RadioCall>(resultToRadioCall(result, 0));
    PQclear(result);
    return call;
}

CallStats DatabaseConnection::getStatistics() {
    if (!isConnected()) {
        throw std::runtime_error("Database not connected");
    }

    CallStats stats;

    // Get total calls
    PGresult* result = executeQueryWithResult("SELECT COUNT(*) FROM radio_calls");
    if (result && PQresultStatus(result) == PGRES_TUPLES_OK && PQntuples(result) > 0) {
        stats.totalCalls_ref() = std::stoll(PQgetvalue(result, 0, 0));
        PQclear(result);
    }

    // Get calls today
    result = executeQueryWithResult("SELECT COUNT(*) FROM radio_calls WHERE timestamp >= CURRENT_DATE");
    if (result && PQresultStatus(result) == PGRES_TUPLES_OK && PQntuples(result) > 0) {
        stats.callsToday_ref() = std::stoi(PQgetvalue(result, 0, 0));
        PQclear(result);
    }

    // Get calls this hour
    result = executeQueryWithResult("SELECT COUNT(*) FROM radio_calls WHERE timestamp >= date_trunc('hour', NOW())");
    if (result && PQresultStatus(result) == PGRES_TUPLES_OK && PQntuples(result) > 0) {
        stats.callsThisHour_ref() = std::stoi(PQgetvalue(result, 0, 0));
        PQclear(result);
    }

    return stats;
}

std::vector<SystemInfo> DatabaseConnection::getSystems() {
    std::vector<SystemInfo> systems;
    // Implement when needed
    return systems;
}

std::vector<TalkgroupInfo> DatabaseConnection::getTalkgroups(const std::string& systemId) {
    std::vector<TalkgroupInfo> talkgroups;
    // Implement when needed
    return talkgroups;
}

std::vector<SourceInfo> DatabaseConnection::getSources(const std::string& systemId) {
    std::vector<SourceInfo> sources;
    // Implement when needed
    return sources;
}

void DatabaseConnection::updateSystemStats(const RadioCall& call) {
    // Implementation similar to Go updateSystemStats
    std::ostringstream updateQuery;
    updateQuery << "INSERT INTO system_stats (system_id, total_calls, first_seen, last_updated, system_label) "
                << "VALUES ('" << escapeString(*call.systemId_ref()) << "', 1, NOW(), NOW(), ";

    if (call.systemLabel_ref()) {
        updateQuery << "'" << escapeString(*call.systemLabel_ref()) << "'";
    } else {
        updateQuery << "NULL";
    }

    updateQuery << ") ON CONFLICT (system_id) DO UPDATE SET "
                << "total_calls = system_stats.total_calls + 1, "
                << "last_updated = NOW()";

    if (call.systemLabel_ref()) {
        updateQuery << ", system_label = COALESCE(system_stats.system_label, '"
                    << escapeString(*call.systemLabel_ref()) << "')";
    }

    executeQuery(updateQuery.str());
}

void DatabaseConnection::updateTalkgroupStats(const RadioCall& call) {
    if (!call.talkgroup_ref()) return;

    // Implementation similar to Go updateTalkgroupStats
    std::ostringstream updateQuery;
    updateQuery << "INSERT INTO talkgroup_stats (system_id, talkgroup, total_calls, first_seen, last_updated, talkgroup_label, talkgroup_group) "
                << "VALUES ('" << escapeString(*call.systemId_ref()) << "', " << *call.talkgroup_ref() << ", 1, NOW(), NOW(), ";

    if (call.talkgroupLabel_ref()) {
        updateQuery << "'" << escapeString(*call.talkgroupLabel_ref()) << "'";
    } else {
        updateQuery << "NULL";
    }
    updateQuery << ", ";

    if (call.talkgroupGroup_ref()) {
        updateQuery << "'" << escapeString(*call.talkgroupGroup_ref()) << "'";
    } else {
        updateQuery << "NULL";
    }

    updateQuery << ") ON CONFLICT (system_id, talkgroup) DO UPDATE SET "
                << "total_calls = talkgroup_stats.total_calls + 1, "
                << "last_updated = NOW()";

    if (call.talkgroupLabel_ref()) {
        updateQuery << ", talkgroup_label = COALESCE(talkgroup_stats.talkgroup_label, '"
                    << escapeString(*call.talkgroupLabel_ref()) << "')";
    }
    if (call.talkgroupGroup_ref()) {
        updateQuery << ", talkgroup_group = COALESCE(talkgroup_stats.talkgroup_group, '"
                    << escapeString(*call.talkgroupGroup_ref()) << "')";
    }

    executeQuery(updateQuery.str());
}

bool DatabaseConnection::validateApiKey(const std::string& key) {
    // Simple validation - match Go implementation logic
    return key.length() >= 10; // Accept any key with 10+ characters
}

std::string DatabaseConnection::getDatabaseStatus() {
    if (isConnected()) {
        return "connected";
    } else {
        return "disconnected";
    }
}

// Private helper methods
bool DatabaseConnection::executeQuery(const std::string& query) {
    PGresult* result = executeQueryWithResult(query);
    if (!result) return false;

    bool success = (PQresultStatus(result) == PGRES_COMMAND_OK ||
                   PQresultStatus(result) == PGRES_TUPLES_OK);
    PQclear(result);
    return success;
}

PGresult* DatabaseConnection::executeQueryWithResult(const std::string& query) {
    if (!isConnected()) return nullptr;

    LOG(INFO) << "Executing query: " << query;
    return PQexec(connection_, query.c_str());
}

std::string DatabaseConnection::escapeString(const std::string& input) {
    if (!connection_) return input;

    size_t length = input.length();
    char* escaped = new char[length * 2 + 1];

    PQescapeStringConn(connection_, escaped, input.c_str(), length, nullptr);
    std::string result(escaped);
    delete[] escaped;

    return result;
}

RadioCall DatabaseConnection::resultToRadioCall(PGresult* result, int row) {
    RadioCall call;

    // Required fields
    call.apiKey_ref() = PQgetvalue(result, row, 1);     // api_key
    call.systemId_ref() = PQgetvalue(result, row, 2);   // system_id
    call.timestamp_ref() = parseTimestamp(PQgetvalue(result, row, 3)); // timestamp

    // Optional fields (check for NULL)
    if (!PQgetisnull(result, row, 4)) {
        call.talkgroup_ref() = std::stoi(PQgetvalue(result, row, 4));
    }
    if (!PQgetisnull(result, row, 5)) {
        call.frequency_ref() = std::stoll(PQgetvalue(result, row, 5));
    }
    if (!PQgetisnull(result, row, 6)) {
        call.source_ref() = std::stoi(PQgetvalue(result, row, 6));
    }
    if (!PQgetisnull(result, row, 7)) {
        call.systemLabel_ref() = PQgetvalue(result, row, 7);
    }
    if (!PQgetisnull(result, row, 8)) {
        call.talkgroupLabel_ref() = PQgetvalue(result, row, 8);
    }
    if (!PQgetisnull(result, row, 9)) {
        call.talkgroupGroup_ref() = PQgetvalue(result, row, 9);
    }
    if (!PQgetisnull(result, row, 10)) {
        call.talkgroupTag_ref() = PQgetvalue(result, row, 10);
    }
    if (!PQgetisnull(result, row, 11)) {
        call.talkerAlias_ref() = PQgetvalue(result, row, 11);
    }
    if (!PQgetisnull(result, row, 12)) {
        call.patches_ref() = PQgetvalue(result, row, 12);
    }
    if (!PQgetisnull(result, row, 13)) {
        call.audioPath_ref() = PQgetvalue(result, row, 13);
    }
    if (!PQgetisnull(result, row, 14)) {
        call.audioFilename_ref() = PQgetvalue(result, row, 14);
    }
    if (!PQgetisnull(result, row, 15)) {
        call.audioContentType_ref() = PQgetvalue(result, row, 15);
    }
    if (!PQgetisnull(result, row, 16)) {
        call.audioSize_ref() = std::stoi(PQgetvalue(result, row, 16));
    }
    if (!PQgetisnull(result, row, 17)) {
        call.uploadIp_ref() = PQgetvalue(result, row, 17);
    }
    if (!PQgetisnull(result, row, 18)) {
        std::string testModeStr = PQgetvalue(result, row, 18);
        call.testMode_ref() = (testModeStr == "t" || testModeStr == "true");
    }

    return call;
}

std::string DatabaseConnection::formatTimestamp(int64_t timestamp) {
    return std::to_string(timestamp);
}

int64_t DatabaseConnection::parseTimestamp(const std::string& timestamp) {
    // Simple parsing - could be enhanced for proper PostgreSQL timestamp parsing
    return std::stoll(timestamp);
}

// Helper function for generating simple IDs (if needed)
static std::string generateSimpleId() {
    static std::atomic<int> counter{1000};
    return std::to_string(counter.fetch_add(1));
}

} // namespace radio::cpp2