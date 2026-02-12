#pragma once

#include <memory>
#include <string>
#include <atomic>
#include <chrono>
#include <folly/io/IOBuf.h>
#include <proxygen/httpserver/HTTPServer.h>
#include <proxygen/httpserver/RequestHandler.h>
#include <proxygen/httpserver/RequestHandlerFactory.h>
#include <proxygen/httpserver/ResponseBuilder.h>
#include <folly/io/async/AsyncTimeout.h>
#include "DatabaseConnection.h"
#include "BackendRouter.h"

namespace learn_meta {

/**
 * Periodic health check timer for backend servers.
 * Calls BackendRouter::performHealthChecks() on a 30-second interval.
 */
class HealthCheckTimeout : public folly::AsyncTimeout {
 public:
  HealthCheckTimeout(folly::EventBase* evb, BackendRouter* router)
      : folly::AsyncTimeout(evb), router_(router) {}

  void timeoutExpired() noexcept override {
    if (router_) {
      router_->performHealthChecks();
    }
    scheduleTimeout(30000);
  }

 private:
  BackendRouter* router_;
};

// Configuration constants
constexpr size_t kMaxRequestBodySize = 10 * 1024 * 1024;  // 10MB
constexpr auto kRequestTimeout = std::chrono::seconds(30);
constexpr size_t kMaxHeaderSize = 8192;  // 8KB

/**
 * Health check endpoint handler
 * Responds to GET /health with a JSON status including dependencies
 *
 * @note Uses RAII - automatically cleaned up when request completes
 */
struct HealthHandler : public proxygen::RequestHandler {
 public:
  void onRequest(std::unique_ptr<proxygen::HTTPMessage> headers) noexcept override;
  void onBody(std::unique_ptr<folly::IOBuf> body) noexcept override;
  void onEOM() noexcept override;
  void onUpgrade(proxygen::UpgradeProtocol proto) noexcept override;
  void requestComplete() noexcept override;
  void onError(proxygen::ProxygenError err) noexcept override;
};

/**
 * Call upload endpoint handler
 * Handles POST /api/call-upload with multipart form data
 *
 * Security:
 * - Validates API key from Authorization header
 * - Enforces request size limits
 * - Validates content type
 *
 * @note Uses RAII - automatically cleaned up when request completes
 */
struct CallUploadHandler : public proxygen::RequestHandler {
 public:
  explicit CallUploadHandler(DatabaseConnection* db, BackendRouter* router)
      : db_(db), router_(router) {}

  void onRequest(std::unique_ptr<proxygen::HTTPMessage> headers) noexcept override;
  void onBody(std::unique_ptr<folly::IOBuf> body) noexcept override;
  void onEOM() noexcept override;
  void onUpgrade(proxygen::UpgradeProtocol proto) noexcept override;
  void requestComplete() noexcept override;
  void onError(proxygen::ProxygenError err) noexcept override;

 private:
  std::unique_ptr<folly::IOBuf> body_;
  size_t bodySize_{0};
  bool isAuthorized_{false};
  std::string apiKey_;
  DatabaseConnection* db_{nullptr};
  BackendRouter* router_{nullptr};
  std::string contentType_;
  std::string acceptHeader_;
};

/**
 * Main HTTP request handler factory
 * Routes requests to appropriate handlers based on path
 *
 * Features:
 * - Request routing
 * - Metrics collection
 * - Request ID generation
 * - Database connection management
 * - Rate limiting (TODO)
 */
struct HandlerFactory : public proxygen::RequestHandlerFactory {
 public:
  HandlerFactory();
  ~HandlerFactory();

  void onServerStart(folly::EventBase* evb) noexcept override;
  void onServerStop() noexcept override;
  proxygen::RequestHandler* onRequest(
      proxygen::RequestHandler* handler,
      proxygen::HTTPMessage* msg) noexcept override;

  // Get database connection (for handlers)
  DatabaseConnection* getDatabase() { return db_.get(); }

  // Get backend router (for handlers)
  BackendRouter* getRouter() { return router_.get(); }

 private:
  std::atomic<uint64_t> requestCount_{0};
  std::atomic<uint64_t> errorCount_{0};
  std::unique_ptr<DatabaseConnection> db_;
  std::unique_ptr<BackendRouter> router_;
  folly::EventBase* evb_{nullptr};
  std::unique_ptr<HealthCheckTimeout> healthCheckTimer_;
};

/**
 * Validates API key from Authorization header
 * @param headers The HTTP headers to check
 * @return pair of (is_valid, api_key)
 */
std::pair<bool, std::string> validateApiKey(
    const proxygen::HTTPMessage& headers) noexcept;

} // namespace learn_meta