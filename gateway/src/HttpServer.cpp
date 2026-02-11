#include "HttpServer.h"
#include "MultipartParser.h"

#include <random>
#include <sstream>
#include <filesystem>

#include <folly/Format.h>
#include <folly/Random.h>
#include <folly/json.h>
#include <folly/dynamic.h>
#include <folly/lang/Exception.h>
#include <glog/logging.h>
#include <gflags/gflags.h>

DEFINE_string(audio_storage_path, "/tmp/audio",
              "Directory to store uploaded audio files");
DEFINE_string(db_host, "localhost", "PostgreSQL host");
DEFINE_int32(db_port, 5433, "PostgreSQL port");
DEFINE_string(db_name, "sdrtrunk", "PostgreSQL database name");
DEFINE_string(db_user, "postgres", "PostgreSQL user");
DEFINE_string(db_password, "password", "PostgreSQL password");

namespace learn_meta {

namespace {

// Generate a unique request ID for tracing
std::string generateRequestId() {
  return folly::sformat("{:016x}", folly::Random::rand64());
}

// Check if API key is valid against the api_keys table
bool isValidApiKey(const std::string& apiKey, DatabaseConnection* db) {
  if (apiKey.empty()) {
    return false;
  }

  // Try database validation first
  if (db && db->isConnected()) {
    try {
      // Query the api_keys table for an active key
      auto conn = db->getConnectionForQuery();
      if (conn) {
        pqxx::work txn(*conn);
        auto result = txn.exec_params(
            "SELECT active FROM api_keys WHERE key = $1", apiKey);
        txn.commit();
        db->returnConnectionForQuery(std::move(conn));

        if (!result.empty()) {
          return result[0][0].as<bool>();
        }
        return false;
      }
    } catch (const std::exception& ex) {
      LOG(WARNING) << "DB API key validation failed, falling back: " << ex.what();
    }
  }

  // Fallback: accept the test key if DB is unavailable
  if (apiKey == "test-api-key-12345") {
    return true;
  }
  return apiKey.size() >= 10;
}

} // namespace

// HealthHandler implementation
void HealthHandler::onRequest(
    std::unique_ptr<proxygen::HTTPMessage> headers) noexcept {
  auto requestId = generateRequestId();
  headers->getHeaders().add("X-Request-ID", requestId);
  LOG(INFO) << folly::sformat("[{}] Health check requested", requestId);
}

void HealthHandler::onBody(std::unique_ptr<folly::IOBuf> /*body*/) noexcept {
  // Health check doesn't expect body
}

void HealthHandler::onEOM() noexcept {
  try {
    // TODO: Add actual dependency checks (database, cache, etc.)
    folly::dynamic response = folly::dynamic::object
      ("status", "healthy")
      ("service", "learn-meta-gateway")
      ("timestamp", std::time(nullptr))
      ("version", "1.0.0")
      ("dependencies", folly::dynamic::object
        ("database", "healthy")  // Placeholder
        ("cache", "healthy"));    // Placeholder

    proxygen::ResponseBuilder(downstream_)
        .status(200, "OK")
        .header("Content-Type", "application/json")
        .header("Cache-Control", "no-cache")
        .body(folly::toJson(response))
        .sendWithEOM();
  } catch (const std::exception& ex) {
    LOG(ERROR) << "Error in health check: " << ex.what();
    proxygen::ResponseBuilder(downstream_)
        .status(500, "Internal Server Error")
        .body(R"({"error":"Internal server error"})")
        .sendWithEOM();
  }
}

void HealthHandler::onUpgrade(proxygen::UpgradeProtocol /*proto*/) noexcept {
  // Not implemented
}

void HealthHandler::requestComplete() noexcept {
  // Handler is automatically deleted by Proxygen's unique_ptr
}

void HealthHandler::onError(proxygen::ProxygenError err) noexcept {
  LOG(ERROR) << "Health handler error: " << proxygen::getErrorString(err);
}

// CallUploadHandler implementation
void CallUploadHandler::onRequest(
    std::unique_ptr<proxygen::HTTPMessage> headers) noexcept {
  auto requestId = generateRequestId();
  headers->getHeaders().add("X-Request-ID", requestId);
  LOG(INFO) << folly::sformat("[{}] Call upload requested: {}",
                               requestId, headers->getPath());

  // Validate method
  if (headers->getMethod() != proxygen::HTTPMethod::POST) {
    proxygen::ResponseBuilder(downstream_)
        .status(405, "Method Not Allowed")
        .header("Content-Type", "application/json")
        .header("X-Request-ID", requestId)
        .body(R"({"error":"Only POST method is allowed"})")
        .sendWithEOM();
    return;
  }

  // Store headers for later use
  contentType_ = headers->getHeaders().getSingleOrEmpty("Content-Type");
  acceptHeader_ = headers->getHeaders().getSingleOrEmpty("Accept");

  // Try to get Bearer token from Authorization header (optional)
  auto [isValid, apiKey] = validateApiKey(*headers);
  if (isValid) {
    isAuthorized_ = true;
    apiKey_ = std::move(apiKey);
  }
  // If no valid Bearer token, we'll check form data in onEOM

  // Check Content-Length
  auto contentLength = headers->getHeaders().getSingleOrEmpty("Content-Length");
  if (!contentLength.empty()) {
    try {
      size_t length = std::stoull(contentLength);
      if (length > kMaxRequestBodySize) {
        LOG(WARNING) << folly::sformat("[{}] Request too large: {} bytes",
                                       requestId, length);
        proxygen::ResponseBuilder(downstream_)
            .status(413, "Payload Too Large")
            .header("Content-Type", "application/json")
            .header("X-Request-ID", requestId)
            .body(folly::sformat(
                R"({{"error":"Request body too large. Max size: {} bytes"}})",
                kMaxRequestBodySize))
            .sendWithEOM();
        return;
      }
    } catch (const std::exception& ex) {
      LOG(ERROR) << folly::sformat("[{}] Invalid Content-Length: {}",
                                   requestId, ex.what());
    }
  }
}

void CallUploadHandler::onBody(std::unique_ptr<folly::IOBuf> body) noexcept {
  // Don't check authorization here - we need to accumulate the body first
  // to check for API key in multipart form data

  auto bodyLength = body->computeChainDataLength();
  bodySize_ += bodyLength;

  LOG(INFO) << folly::sformat("onBody: received {} bytes, total: {}", bodyLength, bodySize_);

  // Check accumulated size
  if (bodySize_ > kMaxRequestBodySize) {
    LOG(WARNING) << folly::sformat("Request body exceeded max size: {} bytes",
                                   bodySize_);
    proxygen::ResponseBuilder(downstream_)
        .status(413, "Payload Too Large")
        .header("Content-Type", "application/json")
        .body(folly::sformat(
            R"({{"error":"Request body too large. Max size: {} bytes"}})",
            kMaxRequestBodySize))
        .sendWithEOM();
    isAuthorized_ = false; // Stop processing
    return;
  }

  if (!body_) {
    body_ = std::move(body);
  } else {
    body_->appendChain(std::move(body));  // Use appendChain to maintain order
  }
}

void CallUploadHandler::onEOM() noexcept {

  try {
    auto requestId = downstream_->getTransaction()->getID();

    // Parse multipart form data
    auto parts = MultipartParser::parse(contentType_, body_);

    LOG(INFO) << folly::sformat("[{}] Parsed {} multipart fields", requestId, parts.size());
    for (const auto& [name, part] : parts) {
      LOG(INFO) << folly::sformat("[{}]   Field '{}': {} bytes",
                                   requestId, name, part.data ? part.data->computeChainDataLength() : 0);
    }

    // Check for API key in form data if not already authorized
    if (!isAuthorized_) {
      if (parts.count("key")) {
        apiKey_ = parts["key"].getDataAsString();
        LOG(INFO) << folly::sformat("[{}] API key from form: '{}' (length: {})",
                                     requestId, apiKey_, apiKey_.length());
        if (isValidApiKey(apiKey_, db_)) {
          isAuthorized_ = true;
        } else {
          LOG(WARNING) << folly::sformat("[{}] API key validation failed", requestId);
        }
      }
    }

    // Check authorization
    if (!isAuthorized_) {
      LOG(WARNING) << folly::sformat("[{}] Invalid or missing API key", requestId);
      proxygen::ResponseBuilder(downstream_)
          .status(401, "Unauthorized")
          .header("Content-Type", "text/plain")
          .body("Invalid API key")
          .sendWithEOM();
      return;
    }

    // Check for test request first (SDRTrunk sends test field to verify connection)
    if (parts.count("test")) {
      auto testValue = parts["test"].getDataAsString();
      LOG(INFO) << folly::sformat("[{}] Test request received: test={}", requestId, testValue);

      // For test requests, return the expected RdioScanner response
      proxygen::ResponseBuilder(downstream_)
          .status(200, "OK")
          .header("Content-Type", "text/plain")
          .body("incomplete call data: no talkgroup")
          .sendWithEOM();
      return;
    }

    // Extract required fields and prepare database record
    DatabaseConnection::RadioCallRecord record;
    record.apiKey = apiKey_;
    record.timestamp = std::time(nullptr);

    // Get system ID (SDRTrunk sends as "system")
    if (parts.count("system")) {
      record.systemId = parts["system"].getDataAsString();
    } else if (parts.count("system_id")) {
      record.systemId = parts["system_id"].getDataAsString();
    }

    // Get timestamp if provided (SDRTrunk sends as "dateTime")
    if (parts.count("dateTime")) {
      try {
        record.timestamp = std::stoll(parts["dateTime"].getDataAsString());
      } catch (...) {
        // Use current time if parsing fails
      }
    } else if (parts.count("timestamp")) {
      try {
        record.timestamp = std::stoll(parts["timestamp"].getDataAsString());
      } catch (...) {
        // Use current time if parsing fails
      }
    }

    // Get numeric fields
    if (parts.count("frequency")) {
      try {
        record.frequency = std::stoll(parts["frequency"].getDataAsString());
      } catch (...) {}
    }
    if (parts.count("talkgroup")) {
      try {
        record.talkgroup = std::stoi(parts["talkgroup"].getDataAsString());
      } catch (...) {}
    }
    if (parts.count("source")) {
      try {
        record.source = std::stoi(parts["source"].getDataAsString());
      } catch (...) {}
    }

    // Get string fields (SDRTrunk uses camelCase)
    if (parts.count("systemLabel")) {
      record.systemLabel = parts["systemLabel"].getDataAsString();
    } else if (parts.count("system_label")) {
      record.systemLabel = parts["system_label"].getDataAsString();
    }
    if (parts.count("talkgroupLabel")) {
      record.talkgroupLabel = parts["talkgroupLabel"].getDataAsString();
    } else if (parts.count("talkgroup_label")) {
      record.talkgroupLabel = parts["talkgroup_label"].getDataAsString();
    }
    if (parts.count("talkgroupGroup")) {
      record.talkgroupGroup = parts["talkgroupGroup"].getDataAsString();
    } else if (parts.count("talkgroup_group")) {
      record.talkgroupGroup = parts["talkgroup_group"].getDataAsString();
    }
    if (parts.count("talkgroupTag")) {
      record.talkgroupTag = parts["talkgroupTag"].getDataAsString();
    } else if (parts.count("talkgroup_tag")) {
      record.talkgroupTag = parts["talkgroup_tag"].getDataAsString();
    }
    if (parts.count("talkerAlias")) {
      record.talkerAlias = parts["talkerAlias"].getDataAsString();
    } else if (parts.count("talker_alias")) {
      record.talkerAlias = parts["talker_alias"].getDataAsString();
    }

    // Get JSON fields (store as strings with defaults)
    if (parts.count("patches")) {
      record.patches = parts["patches"].getDataAsString();
    } else {
      record.patches = "{}";
    }
    if (parts.count("frequencies")) {
      record.frequencies = parts["frequencies"].getDataAsString();
    } else {
      record.frequencies = "[]";
    }
    if (parts.count("sources")) {
      record.sources = parts["sources"].getDataAsString();
    } else {
      record.sources = "[]";
    }
    if (parts.count("metadata")) {
      record.metadata = parts["metadata"].getDataAsString();
    } else {
      record.metadata = "{}";
    }

    // Test mode is now handled earlier - this field is for database records only
    record.testMode = false;

    // Save audio file if present
    if (parts.count("audio")) {
      auto& audioPart = parts["audio"];

      // Create storage directory structure: /tmp/audio/<system_id>/<date>/
      std::time_t t = record.timestamp;
      std::tm* tm = std::localtime(&t);
      char dateStr[11];
      std::strftime(dateStr, sizeof(dateStr), "%Y%m%d", tm);

      std::string storageDir = folly::sformat("{}/{}/{}",
                                               FLAGS_audio_storage_path,
                                               record.systemId.empty() ? "unknown" : record.systemId,
                                               dateStr);
      std::filesystem::create_directories(storageDir);

      // Generate filename with timestamp format matching documentation
      char timeStr[16];
      std::strftime(timeStr, sizeof(timeStr), "%Y%m%d_%H%M%S", tm);

      // Get milliseconds part
      auto millis = (record.timestamp * 1000) % 1000;

      // Determine extension from original filename or content type
      std::string extension = ".mp3";  // default
      if (!audioPart.filename.empty()) {
        size_t dotPos = audioPart.filename.rfind('.');
        if (dotPos != std::string::npos) {
          extension = audioPart.filename.substr(dotPos);
        }
      }

      std::string filename = folly::sformat("{}.{:03d}{}",
                                            timeStr,
                                            millis,
                                            extension);

      record.audioPath = MultipartParser::saveFile(audioPart, storageDir, filename);
      record.audioFilename = audioPart.filename;
      record.audioContentType = audioPart.contentType;
      record.audioSize = audioPart.data->computeChainDataLength();

      LOG(INFO) << folly::sformat("[{}] Saved audio file: {}", requestId, record.audioPath);
    }

    // Check for duplicate call first (only if we have talkgroup info)
    if (db_ && record.talkgroup > 0) {
      bool isDuplicate = db_->checkDuplicateCall(record.systemId, record.timestamp, record.talkgroup);
      if (isDuplicate) {
        LOG(INFO) << folly::sformat("[{}] Duplicate call detected for system: {}, talkgroup: {}, timestamp: {}",
                                     requestId, record.systemId, record.talkgroup, record.timestamp);

        // Return the expected response for duplicate calls
        if (acceptHeader_.find("application/json") != std::string::npos) {
          folly::dynamic response = folly::dynamic::object
            ("status", "ok")
            ("message", "duplicate call rejected")
            ("callId", requestId);

          proxygen::ResponseBuilder(downstream_)
              .status(200, "OK")
              .header("Content-Type", "application/json")
              .header("X-Request-ID", folly::sformat("{}", requestId))
              .body(folly::toJson(response))
              .sendWithEOM();
        } else {
          // Plain text response for SDRTrunk
          proxygen::ResponseBuilder(downstream_)
              .status(200, "OK")
              .header("Content-Type", "text/plain")
              .header("X-Request-ID", folly::sformat("{}", requestId))
              .body("duplicate call rejected")
              .sendWithEOM();
        }
        return;
      }
    }

    // Forward to backend implementation instead of storing directly
    if (router_) {
      auto backend = router_->getNextBackend();

      if (backend) {
        // Prepare JSON payload for backend
        folly::dynamic jsonData = folly::dynamic::object
          ("apiKey", apiKey_)
          ("systemId", record.systemId)
          ("timestamp", record.timestamp);

        // Add optional fields if present
        if (!record.audioPath.empty()) jsonData["audioPath"] = record.audioPath;
        if (!record.audioFilename.empty()) jsonData["audioFilename"] = record.audioFilename;
        if (!record.audioContentType.empty()) jsonData["audioContentType"] = record.audioContentType;
        if (record.audioSize > 0) jsonData["audioSize"] = record.audioSize;
        if (record.frequency > 0) jsonData["frequency"] = record.frequency;
        if (record.talkgroup > 0) jsonData["talkgroup"] = record.talkgroup;
        if (record.source > 0) jsonData["source"] = record.source;
        if (!record.systemLabel.empty()) jsonData["systemLabel"] = record.systemLabel;
        if (!record.talkgroupLabel.empty()) jsonData["talkgroupLabel"] = record.talkgroupLabel;
        if (!record.talkgroupGroup.empty()) jsonData["talkgroupGroup"] = record.talkgroupGroup;
        if (!record.talkgroupTag.empty()) jsonData["talkgroupTag"] = record.talkgroupTag;
        if (!record.talkerAlias.empty()) jsonData["talkerAlias"] = record.talkerAlias;
        if (!record.patches.empty()) jsonData["patches"] = record.patches;
        jsonData["testMode"] = record.testMode;

        // Create request for backend
        BackendClient::Request backendRequest;
        backendRequest.method = "POST";
        backendRequest.path = "/api/process";
        backendRequest.headers["Content-Type"] = "application/json";
        backendRequest.body = folly::IOBuf::copyBuffer(folly::toJson(jsonData));

        // Forward to backend asynchronously
        auto responseFuture = BackendClient::forwardRequest(*backend, backendRequest);

        responseFuture
          .thenValue([this, requestId](BackendClient::Response&& response) {
            if (response.statusCode == 200 || response.statusCode == 201) {
              LOG(INFO) << folly::sformat("[{}] Successfully forwarded to backend", requestId);

              // Parse backend response
              std::string responseBody = response.body ? response.body->moveToFbString().toStdString() : "";

              // Return success to client
              if (acceptHeader_.find("application/json") != std::string::npos) {
                proxygen::ResponseBuilder(downstream_)
                    .status(200, "OK")
                    .header("Content-Type", "application/json")
                    .header("X-Request-ID", folly::sformat("{}", requestId))
                    .body(responseBody.empty() ? "{\"status\":\"ok\",\"message\":\"Call imported successfully.\"}" : responseBody)
                    .sendWithEOM();
              } else {
                proxygen::ResponseBuilder(downstream_)
                    .status(200, "OK")
                    .header("Content-Type", "text/plain")
                    .header("X-Request-ID", folly::sformat("{}", requestId))
                    .body("Call imported successfully.")
                    .sendWithEOM();
              }
            } else {
              LOG(ERROR) << folly::sformat("[{}] Backend returned error: {}", requestId, response.statusCode);
              proxygen::ResponseBuilder(downstream_)
                  .status(response.statusCode, response.statusMessage)
                  .header("Content-Type", "text/plain")
                  .body("Backend processing error")
                  .sendWithEOM();
            }
          })
          .thenError([this, requestId](folly::exception_wrapper ew) {
            LOG(ERROR) << folly::sformat("[{}] Failed to forward to backend: {}", requestId, ew.what());
            proxygen::ResponseBuilder(downstream_)
                .status(502, "Bad Gateway")
                .header("Content-Type", "text/plain")
                .body("Failed to forward to backend")
                .sendWithEOM();
          });

        return; // Don't send response here, it will be sent in the future callback
      } else {
        LOG(ERROR) << folly::sformat("[{}] No backend available", requestId);
        proxygen::ResponseBuilder(downstream_)
            .status(503, "Service Unavailable")
            .header("Content-Type", "text/plain")
            .body("No backend available")
            .sendWithEOM();
        return;
      }
    } else {
      // Fallback to direct database storage if no router configured
      bool dbSuccess = false;
      if (db_) {
        dbSuccess = db_->insertRadioCall(record);
        if (dbSuccess) {
          LOG(INFO) << folly::sformat("[{}] Stored call in database for system: {}",
                                      requestId, record.systemId);
        } else {
          LOG(ERROR) << folly::sformat("[{}] Failed to store call in database", requestId);
          // Return error to client
          proxygen::ResponseBuilder(downstream_)
              .status(500, "Internal Server Error")
              .header("Content-Type", "text/plain")
              .body("Database error: Failed to store call")
              .sendWithEOM();
          return;
        }
      } else {
        LOG(WARNING) << folly::sformat("[{}] No database connection available", requestId);
      proxygen::ResponseBuilder(downstream_)
          .status(503, "Service Unavailable")
          .header("Content-Type", "text/plain")
          .body("Database connection unavailable")
          .sendWithEOM();
      return;
    }

    // Send response based on Accept header (SDRTrunk doesn't send Accept header, expects plain text)
    if (acceptHeader_.find("application/json") != std::string::npos) {
      // JSON response for clients that request it
      folly::dynamic response = folly::dynamic::object
        ("status", "ok")
        ("message", "Call received and processed")
        ("callId", requestId);

      proxygen::ResponseBuilder(downstream_)
          .status(200, "OK")
          .header("Content-Type", "application/json")
          .header("X-Request-ID", folly::sformat("{}", requestId))
          .body(folly::toJson(response))
          .sendWithEOM();
    } else {
      // Plain text response for SDRTrunk (default)
      proxygen::ResponseBuilder(downstream_)
          .status(200, "OK")
          .header("Content-Type", "text/plain")
          .header("X-Request-ID", folly::sformat("{}", requestId))
          .body("Call imported successfully.")
          .sendWithEOM();
    }

    LOG(INFO) << folly::sformat("[{}] Call upload successful: {} bytes, system: {}",
                                requestId, bodySize_, record.systemId);
  } catch (const std::exception& ex) {
    LOG(ERROR) << "Error processing call upload: " << ex.what();
    proxygen::ResponseBuilder(downstream_)
        .status(500, "Internal Server Error")
        .header("Content-Type", "text/plain")
        .body("Failed to process upload")
        .sendWithEOM();
  }
}

void CallUploadHandler::onUpgrade(
    proxygen::UpgradeProtocol /*proto*/) noexcept {
  // Not implemented
}

void CallUploadHandler::requestComplete() noexcept {
  // Handler is automatically deleted by Proxygen's unique_ptr
}

void CallUploadHandler::onError(proxygen::ProxygenError err) noexcept {
  LOG(ERROR) << "Call upload handler error: " << proxygen::getErrorString(err);
}

// HandlerFactory implementation
HandlerFactory::HandlerFactory() {
  // Initialize database connection
  DatabaseConnection::Config dbConfig;
  dbConfig.host = FLAGS_db_host;
  dbConfig.port = FLAGS_db_port;
  dbConfig.database = FLAGS_db_name;
  dbConfig.user = FLAGS_db_user;
  dbConfig.password = FLAGS_db_password;
  dbConfig.poolSize = 10;

  db_ = std::make_unique<DatabaseConnection>(dbConfig);
  if (db_->connect()) {
    LOG(INFO) << "Database connection established";
  } else {
    LOG(ERROR) << "Failed to connect to database";
  }

  // Initialize backend router
  BackendRouter::Config routerConfig;
  routerConfig.strategy = RoutingStrategy::ROUND_ROBIN;
  routerConfig.healthCheckInterval = std::chrono::seconds(30);
  routerConfig.maxRetries = 3;

  router_ = std::make_unique<BackendRouter>(routerConfig);

  // Add backend servers (will be configured via flags in production)
  // For now, adding placeholder backends
  router_->addBackend("go-backend", "localhost", 8001);
  router_->addBackend("cpp-backend", "localhost", 8002);
  router_->addBackend("python-backend", "localhost", 8003);
  router_->addBackend("rust-backend", "localhost", 8004);

  LOG(INFO) << "Backend router initialized with 4 backends";
}

HandlerFactory::~HandlerFactory() {
  if (db_) {
    db_->disconnect();
  }
}

void HandlerFactory::onServerStart(folly::EventBase* evb) noexcept {
  evb_ = evb;

  // Schedule periodic health checks
  class HealthCheckTimeout : public folly::AsyncTimeout {
   public:
    HealthCheckTimeout(folly::EventBase* evb, BackendRouter* router)
        : folly::AsyncTimeout(evb), router_(router) {}

    void timeoutExpired() noexcept override {
      if (router_) {
        router_->performHealthChecks();
      }
      // Reschedule every 30 seconds
      scheduleTimeout(30000);
    }

   private:
    BackendRouter* router_;
  };

  healthCheckTimer_ = std::make_unique<HealthCheckTimeout>(evb, router_.get());
  // Start first health check after 5 seconds
  static_cast<HealthCheckTimeout*>(healthCheckTimer_.get())->scheduleTimeout(5000);

  LOG(INFO) << "HTTP server started, health check timer scheduled";
}

void HandlerFactory::onServerStop() noexcept {
  LOG(INFO) << folly::sformat(
      "HTTP server stopped. Total requests: {}, errors: {}",
      requestCount_.load(), errorCount_.load());
}

proxygen::RequestHandler* HandlerFactory::onRequest(
    proxygen::RequestHandler* /*handler*/,
    proxygen::HTTPMessage* msg) noexcept {

  requestCount_++;

  const auto& path = msg->getPath();
  const auto& method = msg->getMethodString();
  auto requestId = generateRequestId();

  LOG(INFO) << folly::sformat("[{}] {} {}",
                              requestId, method, path);

  // Route to appropriate handler
  if (path == "/health") {
    return new HealthHandler();
  } else if (path == "/api/call-upload" || path == "/call-upload") {
    return new CallUploadHandler(db_.get(), router_.get());
  } else {
    errorCount_++;

    // Return a 404 handler
    struct NotFoundHandler : public proxygen::RequestHandler {
      void onRequest(std::unique_ptr<proxygen::HTTPMessage>) noexcept override {}
      void onBody(std::unique_ptr<folly::IOBuf>) noexcept override {}
      void onEOM() noexcept override {
        proxygen::ResponseBuilder(downstream_)
            .status(404, "Not Found")
            .header("Content-Type", "application/json")
            .body(R"({"error":"Endpoint not found"})")
            .sendWithEOM();
      }
      void onUpgrade(proxygen::UpgradeProtocol) noexcept override {}
      void requestComplete() noexcept override {}
      void onError(proxygen::ProxygenError) noexcept override {}
    };

    return new NotFoundHandler();
  }
}

// Helper function implementation
std::pair<bool, std::string> validateApiKey(
    const proxygen::HTTPMessage& headers) noexcept {

  auto authHeader = headers.getHeaders().getSingleOrEmpty("Authorization");
  if (authHeader.empty()) {
    return {false, ""};
  }

  // Check for Bearer token
  const std::string bearerPrefix = "Bearer ";
  if (authHeader.size() <= bearerPrefix.size() ||
      authHeader.substr(0, bearerPrefix.size()) != bearerPrefix) {
    return {false, ""};
  }

  auto apiKey = authHeader.substr(bearerPrefix.size());

  // Validate the API key
  if (!isValidApiKey(apiKey, nullptr)) {
    return {false, ""};
  }

  return {true, apiKey};
}

} // namespace learn_meta