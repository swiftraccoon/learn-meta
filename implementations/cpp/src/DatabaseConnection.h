#pragma once

#include "radio_types.h"
#include <libpq-fe.h>
#include <memory>
#include <string>
#include <vector>

namespace radio::cpp2 {

class DatabaseConnection {
public:
    explicit DatabaseConnection(const std::string& connectionString);
    ~DatabaseConnection();

    // Connection management
    bool connect();
    void disconnect();
    bool isConnected() const;
    std::string getError() const;

    // Call operations
    std::string storeCall(const RadioCall& call);
    std::vector<RadioCall> getRecentCalls(int limit);
    std::vector<RadioCall> queryCalls(const CallQuery& query);
    std::unique_ptr<RadioCall> getCall(const std::string& callId);

    // Statistics operations
    CallStats getStatistics();
    std::vector<SystemInfo> getSystems();
    std::vector<TalkgroupInfo> getTalkgroups(const std::string& systemId);
    std::vector<SourceInfo> getSources(const std::string& systemId);

    // System/Talkgroup stats management
    void updateSystemStats(const RadioCall& call);
    void updateTalkgroupStats(const RadioCall& call);

    // API key validation
    bool validateApiKey(const std::string& key);

    // Health check
    std::string getDatabaseStatus();

private:
    std::string connectionString_;
    PGconn* connection_;

    // Helper methods
    bool executeQuery(const std::string& query);
    PGresult* executeQueryWithResult(const std::string& query);
    std::string escapeString(const std::string& input);
    RadioCall resultToRadioCall(PGresult* result, int row);
    std::string formatTimestamp(int64_t timestamp);
    int64_t parseTimestamp(const std::string& timestamp);
};

} // namespace radio::cpp2