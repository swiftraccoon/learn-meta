#pragma once

#include "RadioService.h"
#include "DatabaseConnection.h"
#include <memory>

namespace radio::cpp2 {

class RadioServiceHandler : public apache::thrift::ServiceHandler<RadioService> {
public:
    explicit RadioServiceHandler(std::shared_ptr<DatabaseConnection> db);

    // Core upload endpoint
    void sync_uploadCall(UploadResponse& response, std::unique_ptr<RadioCall> call) override;

    // Query endpoints
    void sync_getRecentCalls(std::vector<RadioCall>& calls, std::int32_t limit) override;
    void sync_queryCalls(std::vector<RadioCall>& calls, std::unique_ptr<CallQuery> query) override;
    void sync_getCall(RadioCall& call, std::unique_ptr<std::string> callId) override;

    // Statistics
    void sync_getStatistics(CallStats& stats) override;
    void sync_getSystems(std::vector<SystemInfo>& systems) override;
    void sync_getTalkgroups(std::vector<TalkgroupInfo>& talkgroups, std::unique_ptr<std::string> systemId) override;
    void sync_getSources(std::vector<SourceInfo>& sources, std::unique_ptr<std::string> systemId) override;

    // Health check
    void sync_getHealth(HealthStatus& health) override;

    // API key validation
    bool sync_validateApiKey(std::unique_ptr<std::string> key) override;

private:
    std::shared_ptr<DatabaseConnection> db_;

    // Helper methods
    std::string generateCallId();
    bool isValidApiKey(const std::string& key);
    void updateSystemStats(const RadioCall& call);
    void updateTalkgroupStats(const RadioCall& call);
};

} // namespace radio::cpp2