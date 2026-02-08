#include "RadioServiceHandler.h"
#include <glog/logging.h>
#include <chrono>
#include <sstream>

namespace radio::cpp2 {

RadioServiceHandler::RadioServiceHandler(std::shared_ptr<DatabaseConnection> db)
    : db_(std::move(db)) {
}

void RadioServiceHandler::sync_uploadCall(UploadResponse& response, std::unique_ptr<RadioCall> call) {
    try {
        // Validate API key
        if (!isValidApiKey(*call->apiKey_ref())) {
            response.status_ref() = "error";
            response.message_ref() = "Invalid API key";
            return;
        }

        // Store the call in database
        std::string callId = db_->storeCall(*call);

        // Set success response
        response.status_ref() = "ok";
        response.message_ref() = "Call processed successfully";
        response.callId_ref() = callId;

        LOG(INFO) << "Successfully processed call with ID: " << callId;

    } catch (const std::exception& e) {
        LOG(ERROR) << "Failed to process call: " << e.what();
        response.status_ref() = "error";
        response.message_ref() = std::string("Failed to process call: ") + e.what();
    }
}

void RadioServiceHandler::sync_getRecentCalls(std::vector<RadioCall>& calls, std::int32_t limit) {
    try {
        calls = db_->getRecentCalls(limit);
        LOG(INFO) << "Retrieved " << calls.size() << " recent calls";
    } catch (const std::exception& e) {
        LOG(ERROR) << "Failed to get recent calls: " << e.what();
        calls.clear();
    }
}

void RadioServiceHandler::sync_queryCalls(std::vector<RadioCall>& calls, std::unique_ptr<CallQuery> query) {
    try {
        calls = db_->queryCalls(*query);
        LOG(INFO) << "Query returned " << calls.size() << " calls";
    } catch (const std::exception& e) {
        LOG(ERROR) << "Failed to query calls: " << e.what();
        calls.clear();
    }
}

void RadioServiceHandler::sync_getCall(RadioCall& call, std::unique_ptr<std::string> callId) {
    try {
        auto result = db_->getCall(*callId);
        if (result) {
            call = *result;
            LOG(INFO) << "Retrieved call with ID: " << *callId;
        } else {
            // Return empty call or throw exception for not found
            LOG(WARNING) << "Call not found with ID: " << *callId;
        }
    } catch (const std::exception& e) {
        LOG(ERROR) << "Failed to get call: " << e.what();
    }
}

void RadioServiceHandler::sync_getStatistics(CallStats& stats) {
    try {
        stats = db_->getStatistics();
        LOG(INFO) << "Retrieved call statistics";
    } catch (const std::exception& e) {
        LOG(ERROR) << "Failed to get statistics: " << e.what();
        // Set default values
        stats.totalCalls_ref() = 0;
        stats.callsToday_ref() = 0;
        stats.callsThisHour_ref() = 0;
    }
}

void RadioServiceHandler::sync_getSystems(std::vector<SystemInfo>& systems) {
    try {
        systems = db_->getSystems();
        LOG(INFO) << "Retrieved " << systems.size() << " systems";
    } catch (const std::exception& e) {
        LOG(ERROR) << "Failed to get systems: " << e.what();
        systems.clear();
    }
}

void RadioServiceHandler::sync_getTalkgroups(std::vector<TalkgroupInfo>& talkgroups, std::unique_ptr<std::string> systemId) {
    try {
        talkgroups = db_->getTalkgroups(*systemId);
        LOG(INFO) << "Retrieved " << talkgroups.size() << " talkgroups for system " << *systemId;
    } catch (const std::exception& e) {
        LOG(ERROR) << "Failed to get talkgroups: " << e.what();
        talkgroups.clear();
    }
}

void RadioServiceHandler::sync_getSources(std::vector<SourceInfo>& sources, std::unique_ptr<std::string> systemId) {
    try {
        sources = db_->getSources(*systemId);
        LOG(INFO) << "Retrieved " << sources.size() << " sources for system " << *systemId;
    } catch (const std::exception& e) {
        LOG(ERROR) << "Failed to get sources: " << e.what();
        sources.clear();
    }
}

void RadioServiceHandler::sync_getHealth(HealthStatus& health) {
    try {
        health.status_ref() = "healthy";
        health.timestamp_ref() = std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::system_clock::now().time_since_epoch()
        ).count();
        health.version_ref() = "1.0.0";
        health.databaseStatus_ref() = db_->getDatabaseStatus();

        LOG(INFO) << "Health check completed";
    } catch (const std::exception& e) {
        LOG(ERROR) << "Failed to get health status: " << e.what();
        health.status_ref() = "unhealthy";
        health.timestamp_ref() = 0;
        health.version_ref() = "1.0.0";
        health.databaseStatus_ref() = "error";
    }
}

bool RadioServiceHandler::sync_validateApiKey(std::unique_ptr<std::string> key) {
    try {
        bool result = db_->validateApiKey(*key);
        LOG(INFO) << "API key validation: " << (result ? "valid" : "invalid");
        return result;
    } catch (const std::exception& e) {
        LOG(ERROR) << "Failed to validate API key: " << e.what();
        return false;
    }
}

// Private helper methods
std::string RadioServiceHandler::generateCallId() {
    static std::atomic<int> counter{1000};
    return std::to_string(counter.fetch_add(1));
}

bool RadioServiceHandler::isValidApiKey(const std::string& key) {
    return db_->validateApiKey(key);
}

void RadioServiceHandler::updateSystemStats(const RadioCall& call) {
    db_->updateSystemStats(call);
}

void RadioServiceHandler::updateTalkgroupStats(const RadioCall& call) {
    db_->updateTalkgroupStats(call);
}

} // namespace radio::cpp2