#include "HttpBridge.h"
#include <folly/json.h>
#include <folly/String.h>
#include <glog/logging.h>
#include <proxygen/httpserver/ResponseBuilder.h>
#include <chrono>
#include <thread>
#include <signal.h>

namespace radio::cpp2 {

// HttpBridge Implementation
HttpBridge::HttpBridge(std::shared_ptr<RadioServiceHandler> handler)
    : handler_(std::move(handler)), running_(false) {
}

HttpBridge::~HttpBridge() {
    stop();
}

void HttpBridge::start(uint16_t port) {
    if (running_) {
        LOG(WARNING) << "HttpBridge already running";
        return;
    }

    std::vector<proxygen::HTTPServer::IPConfig> IPs = {
        {folly::SocketAddress("0.0.0.0", port, true), proxygen::HTTPServer::Protocol::HTTP}
    };

    proxygen::HTTPServerOptions options;
    options.threads = 4;
    options.idleTimeout = std::chrono::milliseconds(60000);
    options.shutdownOn = {SIGINT, SIGTERM};
    options.handlerFactories = proxygen::RequestHandlerChain()
        .addThen<RadioRequestHandlerFactory>(handler_)
        .build();

    server_ = std::make_unique<proxygen::HTTPServer>(std::move(options));
    server_->bind(IPs);

    LOG(INFO) << "Starting C++ HTTP Bridge on port " << port;

    // Start server in a separate thread
    std::thread serverThread([this]() {
        server_->start();
    });
    serverThread.detach();

    running_ = true;
}

void HttpBridge::stop() {
    if (running_ && server_) {
        server_->stop();
        running_ = false;
        LOG(INFO) << "HttpBridge stopped";
    }
}

// RadioRequestHandler Implementation
RadioRequestHandler::RadioRequestHandler(std::shared_ptr<RadioServiceHandler> handler)
    : handler_(std::move(handler)) {
}

void RadioRequestHandler::onRequest(std::unique_ptr<proxygen::HTTPMessage> headers) noexcept {
    request_ = std::move(headers);
    path_ = request_->getPath();
    method_ = request_->getMethodString();

    LOG(INFO) << "Received " << method_ << " request for " << path_;
}

void RadioRequestHandler::onBody(std::unique_ptr<folly::IOBuf> body) noexcept {
    if (body_) {
        body_->prependChain(std::move(body));
    } else {
        body_ = std::move(body);
    }
}

void RadioRequestHandler::onEOM() noexcept {
    try {
        if (path_ == "/api/process" && method_ == "POST") {
            handleProcessCall();
        } else if (path_ == "/health" && method_ == "GET") {
            handleHealthCheck();
        } else if (path_ == "/stats" && method_ == "GET") {
            handleStats();
        } else if (path_ == "/api/calls/recent" && method_ == "GET") {
            handleRecentCalls();
        } else {
            sendErrorResponse(404, "Not Found");
        }
    } catch (const std::exception& e) {
        LOG(ERROR) << "Error handling request: " << e.what();
        sendErrorResponse(500, "Internal Server Error");
    }
}

void RadioRequestHandler::onUpgrade(proxygen::UpgradeProtocol proto) noexcept {
}

void RadioRequestHandler::requestComplete() noexcept {
    delete this;
}

void RadioRequestHandler::onError(proxygen::ProxygenError err) noexcept {
    LOG(ERROR) << "Request error: " << proxygen::getErrorString(err);
    delete this;
}

void RadioRequestHandler::handleProcessCall() {
    if (!body_) {
        sendErrorResponse(400, "Missing request body");
        return;
    }

    // Get content type from headers
    const auto& headers = request_->getHeaders();
    std::string contentType = headers.getSingleOrEmpty("Content-Type");

    std::unique_ptr<RadioCall> radioCall;

    if (contentType.find("application/json") == 0) {
        // Handle JSON from gateway
        std::string bodyStr = body_->to<std::string>();
        radioCall = parseJsonToRadioCall(bodyStr);
    } else if (contentType.find("multipart/form-data") == 0) {
        // Handle multipart from direct SDRTrunk uploads
        std::string bodyStr = body_->to<std::string>();
        radioCall = parseMultipartToRadioCall(contentType, bodyStr);
    } else {
        sendErrorResponse(400, "Expected application/json or multipart/form-data");
        return;
    }

    if (!radioCall) {
        sendErrorResponse(400, "Failed to parse request data");
        return;
    }

    // Process call through Thrift handler
    UploadResponse response;
    handler_->sync_uploadCall(response, std::move(radioCall));

    // Send JSON response
    std::string jsonResponse = uploadResponseToJson(response);
    sendJsonResponse(200, jsonResponse);
}

void RadioRequestHandler::handleHealthCheck() {
    HealthStatus health;
    handler_->sync_getHealth(health);

    std::string jsonResponse = healthStatusToJson(health);
    sendJsonResponse(200, jsonResponse);
}

void RadioRequestHandler::handleStats() {
    CallStats stats;
    handler_->sync_getStatistics(stats);

    std::string jsonResponse = callStatsToJson(stats);
    sendJsonResponse(200, jsonResponse);
}

void RadioRequestHandler::handleRecentCalls() {
    std::vector<RadioCall> calls;
    handler_->sync_getRecentCalls(calls, 10); // Default limit of 10

    // Convert to JSON array
    folly::dynamic jsonArray = folly::dynamic::array;
    for (const auto& call : calls) {
        folly::dynamic jsonCall = folly::dynamic::object;
        jsonCall["systemId"] = *call.systemId_ref();
        jsonCall["timestamp"] = *call.timestamp_ref();

        if (call.talkgroup_ref()) {
            jsonCall["talkgroup"] = *call.talkgroup_ref();
        }
        if (call.frequency_ref()) {
            jsonCall["frequency"] = *call.frequency_ref();
        }
        if (call.systemLabel_ref()) {
            jsonCall["systemLabel"] = *call.systemLabel_ref();
        }
        if (call.talkgroupLabel_ref()) {
            jsonCall["talkgroupLabel"] = *call.talkgroupLabel_ref();
        }

        jsonArray.push_back(jsonCall);
    }

    std::string jsonResponse = folly::toJson(jsonArray);
    sendJsonResponse(200, jsonResponse);
}

void RadioRequestHandler::sendJsonResponse(int status, const std::string& json) {
    proxygen::ResponseBuilder(downstream_)
        .status(status, "OK")
        .header("Content-Type", "application/json")
        .header("Access-Control-Allow-Origin", "*")
        .body(json)
        .sendWithEOM();
}

void RadioRequestHandler::sendErrorResponse(int status, const std::string& message) {
    folly::dynamic errorJson = folly::dynamic::object
        ("status", "error")
        ("message", message);

    std::string json = folly::toJson(errorJson);
    proxygen::ResponseBuilder(downstream_)
        .status(status, message)
        .header("Content-Type", "application/json")
        .header("Access-Control-Allow-Origin", "*")
        .body(json)
        .sendWithEOM();
}

std::unique_ptr<RadioCall> RadioRequestHandler::parseMultipartToRadioCall(
    const std::string& contentType, const std::string& body) {

    MultipartParser parser(contentType);
    if (!parser.parse(body)) {
        LOG(ERROR) << "Failed to parse multipart data";
        return nullptr;
    }

    auto call = std::make_unique<RadioCall>();

    // Required fields
    if (parser.hasField("key")) {
        call->apiKey_ref() = parser.getField("key");
    } else {
        LOG(ERROR) << "Missing required field: key";
        return nullptr;
    }

    if (parser.hasField("system")) {
        call->systemId_ref() = parser.getField("system");
    } else {
        LOG(ERROR) << "Missing required field: system";
        return nullptr;
    }

    if (parser.hasField("dateTime")) {
        try {
            call->timestamp_ref() = std::stoll(parser.getField("dateTime"));
        } catch (const std::exception& e) {
            LOG(ERROR) << "Invalid dateTime field: " << e.what();
            return nullptr;
        }
    } else {
        // Use current time if not provided
        call->timestamp_ref() = std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::system_clock::now().time_since_epoch()
        ).count();
    }

    // Optional fields
    if (parser.hasField("talkgroup")) {
        try {
            call->talkgroup_ref() = std::stoi(parser.getField("talkgroup"));
        } catch (const std::exception& e) {
            LOG(WARNING) << "Invalid talkgroup field: " << e.what();
        }
    }

    if (parser.hasField("frequency")) {
        try {
            call->frequency_ref() = std::stoll(parser.getField("frequency"));
        } catch (const std::exception& e) {
            LOG(WARNING) << "Invalid frequency field: " << e.what();
        }
    }

    if (parser.hasField("source")) {
        try {
            call->source_ref() = std::stoi(parser.getField("source"));
        } catch (const std::exception& e) {
            LOG(WARNING) << "Invalid source field: " << e.what();
        }
    }

    if (parser.hasField("systemLabel")) {
        call->systemLabel_ref() = parser.getField("systemLabel");
    }

    if (parser.hasField("talkgroupLabel")) {
        call->talkgroupLabel_ref() = parser.getField("talkgroupLabel");
    }

    if (parser.hasField("talkgroupGroup")) {
        call->talkgroupGroup_ref() = parser.getField("talkgroupGroup");
    }

    if (parser.hasField("talkgroupTag")) {
        call->talkgroupTag_ref() = parser.getField("talkgroupTag");
    }

    if (parser.hasField("talkerAlias")) {
        call->talkerAlias_ref() = parser.getField("talkerAlias");
    }

    if (parser.hasField("patches")) {
        call->patches_ref() = parser.getField("patches");
    }

    // Audio file handling
    for (const auto& field : parser.getAllFields()) {
        if (field.name == "audio" && !field.filename.empty()) {
            call->audioFilename_ref() = field.filename;
            call->audioContentType_ref() = field.contentType;
            call->audioSize_ref() = static_cast<int32_t>(field.content.size());
            // Note: In a real implementation, we'd save the audio data to disk
            // and set audioPath_ref() to the file path
            break;
        }
    }

    // Set processing metadata
    call->processed_ref() = true;
    call->processingTime_ref() = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()
    ).count();

    return call;
}

std::string RadioRequestHandler::uploadResponseToJson(const UploadResponse& response) {
    folly::dynamic json = folly::dynamic::object
        ("status", *response.status_ref())
        ("message", *response.message_ref());

    if (response.callId_ref()) {
        json["callId"] = *response.callId_ref();
    }

    return folly::toJson(json);
}

std::string RadioRequestHandler::callStatsToJson(const CallStats& stats) {
    folly::dynamic json = folly::dynamic::object
        ("totalCalls", *stats.totalCalls_ref())
        ("callsToday", *stats.callsToday_ref())
        ("callsThisHour", *stats.callsThisHour_ref());

    return folly::toJson(json);
}

std::string RadioRequestHandler::healthStatusToJson(const HealthStatus& health) {
    folly::dynamic json = folly::dynamic::object
        ("status", *health.status_ref())
        ("timestamp", *health.timestamp_ref())
        ("version", *health.version_ref())
        ("databaseStatus", *health.databaseStatus_ref());

    return folly::toJson(json);
}

std::unique_ptr<RadioCall> RadioRequestHandler::parseJsonToRadioCall(const std::string& json) {
    try {
        folly::dynamic jsonData = folly::parseJson(json);
        auto call = std::make_unique<RadioCall>();

        // Required fields
        if (jsonData.count("apiKey")) {
            call->apiKey_ref() = jsonData["apiKey"].asString();
        } else {
            LOG(ERROR) << "Missing required field: apiKey";
            return nullptr;
        }

        if (jsonData.count("systemId")) {
            call->systemId_ref() = jsonData["systemId"].asString();
        } else {
            LOG(ERROR) << "Missing required field: systemId";
            return nullptr;
        }

        if (jsonData.count("timestamp")) {
            call->timestamp_ref() = jsonData["timestamp"].asInt();
        } else {
            // Use current time if not provided
            call->timestamp_ref() = std::chrono::duration_cast<std::chrono::seconds>(
                std::chrono::system_clock::now().time_since_epoch()
            ).count();
        }

        // Optional fields
        if (jsonData.count("talkgroup") && !jsonData["talkgroup"].isNull()) {
            call->talkgroup_ref() = jsonData["talkgroup"].asInt();
        }

        if (jsonData.count("frequency") && !jsonData["frequency"].isNull()) {
            call->frequency_ref() = jsonData["frequency"].asInt();
        }

        if (jsonData.count("source") && !jsonData["source"].isNull()) {
            call->source_ref() = jsonData["source"].asInt();
        }

        if (jsonData.count("systemLabel") && !jsonData["systemLabel"].isNull()) {
            call->systemLabel_ref() = jsonData["systemLabel"].asString();
        }

        if (jsonData.count("talkgroupLabel") && !jsonData["talkgroupLabel"].isNull()) {
            call->talkgroupLabel_ref() = jsonData["talkgroupLabel"].asString();
        }

        if (jsonData.count("talkgroupGroup") && !jsonData["talkgroupGroup"].isNull()) {
            call->talkgroupGroup_ref() = jsonData["talkgroupGroup"].asString();
        }

        if (jsonData.count("talkgroupTag") && !jsonData["talkgroupTag"].isNull()) {
            call->talkgroupTag_ref() = jsonData["talkgroupTag"].asString();
        }

        if (jsonData.count("talkerAlias") && !jsonData["talkerAlias"].isNull()) {
            call->talkerAlias_ref() = jsonData["talkerAlias"].asString();
        }

        if (jsonData.count("patches") && !jsonData["patches"].isNull()) {
            call->patches_ref() = jsonData["patches"].asString();
        }

        if (jsonData.count("audioPath") && !jsonData["audioPath"].isNull()) {
            call->audioPath_ref() = jsonData["audioPath"].asString();
        }

        if (jsonData.count("audioFilename") && !jsonData["audioFilename"].isNull()) {
            call->audioFilename_ref() = jsonData["audioFilename"].asString();
        }

        if (jsonData.count("audioContentType") && !jsonData["audioContentType"].isNull()) {
            call->audioContentType_ref() = jsonData["audioContentType"].asString();
        }

        if (jsonData.count("audioSize") && !jsonData["audioSize"].isNull()) {
            call->audioSize_ref() = jsonData["audioSize"].asInt();
        }

        if (jsonData.count("uploadIp") && !jsonData["uploadIp"].isNull()) {
            call->uploadIp_ref() = jsonData["uploadIp"].asString();
        }

        if (jsonData.count("testMode")) {
            call->testMode_ref() = jsonData["testMode"].asBool();
        }

        // Set processing metadata
        call->processed_ref() = true;
        call->processingTime_ref() = std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::system_clock::now().time_since_epoch()
        ).count();

        LOG(INFO) << "Successfully parsed JSON to RadioCall";
        return call;

    } catch (const std::exception& e) {
        LOG(ERROR) << "Failed to parse JSON: " << e.what();
        return nullptr;
    }
}

// RadioRequestHandlerFactory Implementation
RadioRequestHandlerFactory::RadioRequestHandlerFactory(std::shared_ptr<RadioServiceHandler> handler)
    : handler_(std::move(handler)) {
}

void RadioRequestHandlerFactory::onServerStart(folly::EventBase* evb) noexcept {
    LOG(INFO) << "RadioRequestHandlerFactory server started";
}

void RadioRequestHandlerFactory::onServerStop() noexcept {
    LOG(INFO) << "RadioRequestHandlerFactory server stopped";
}

proxygen::RequestHandler* RadioRequestHandlerFactory::onRequest(
    proxygen::RequestHandler* handler,
    proxygen::HTTPMessage* msg) noexcept {

    return new RadioRequestHandler(handler_);
}

} // namespace radio::cpp2