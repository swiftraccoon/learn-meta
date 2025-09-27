#pragma once

#include <string>
#include <vector>
#include <atomic>
#include <memory>
#include <map>
#include <chrono>
#include <folly/Uri.h>
#include <folly/io/IOBuf.h>
#include <folly/futures/Future.h>
#include <proxygen/lib/http/HTTPMessage.h>
#include <folly/io/async/AsyncTimeout.h>
#include <folly/io/async/EventBase.h>

namespace learn_meta {

/**
 * Backend server configuration
 */
struct BackendServer {
  std::string name;
  std::string host;
  int port;
  bool healthy{true};
  std::chrono::steady_clock::time_point lastHealthCheck;
};

/**
 * Backend routing strategy
 */
enum class RoutingStrategy {
  ROUND_ROBIN,  // Default: rotate through backends
  RANDOM,       // Random selection
  LEAST_CONN,   // Route to server with fewest connections
  STICKY        // Session-based routing
};

/**
 * Router for distributing requests to backend services
 *
 * Features:
 * - Multiple routing strategies
 * - Health checking
 * - Automatic failover
 * - Request retry logic
 */
class BackendRouter {
 public:
  struct Config {
    RoutingStrategy strategy = RoutingStrategy::ROUND_ROBIN;
    std::chrono::seconds healthCheckInterval{30};
    int maxRetries = 3;
    std::chrono::milliseconds requestTimeout{5000};
  };

  explicit BackendRouter(const Config& config);
  ~BackendRouter();

  // Add a backend server
  void addBackend(const std::string& name, const std::string& host, int port);

  // Remove a backend server
  void removeBackend(const std::string& name);

  // Get next backend based on routing strategy
  BackendServer* getNextBackend();

  // Get backend by name
  BackendServer* getBackend(const std::string& name);

  // Mark backend as healthy/unhealthy
  void setBackendHealth(const std::string& name, bool healthy);

  // Get all backends
  std::vector<BackendServer> getBackends() const;

  // Route based on path pattern
  BackendServer* routeByPath(const std::string& path);

  // Get routing statistics
  struct Stats {
    size_t totalRequests{0};
    size_t failedRequests{0};
    std::map<std::string, size_t> requestsByBackend;
  };

  Stats getStats() const;

 private:
  Config config_;
  std::vector<BackendServer> backends_;
  std::atomic<size_t> roundRobinIndex_{0};
  mutable std::atomic<size_t> totalRequests_{0};
  mutable std::atomic<size_t> failedRequests_{0};
  mutable std::map<std::string, std::atomic<size_t>> requestsByBackend_;

  // Path-based routing rules
  std::map<std::string, std::string> pathRoutes_;

  // Health check timer
  std::unique_ptr<folly::AsyncTimeout> healthCheckTimer_;

  // Perform health checks on all backends
  void performHealthChecks();

  // Select backend based on strategy
  BackendServer* selectByRoundRobin();
  BackendServer* selectByRandom();
  BackendServer* selectByLeastConn();
};

/**
 * HTTP client for forwarding requests to backends
 */
class BackendClient {
 public:
  struct Request {
    std::string method;
    std::string path;
    std::map<std::string, std::string> headers;
    std::unique_ptr<folly::IOBuf> body;
  };

  struct Response {
    int statusCode;
    std::string statusMessage;
    std::map<std::string, std::string> headers;
    std::unique_ptr<folly::IOBuf> body;
  };

  // Forward request to backend
  static folly::Future<Response> forwardRequest(
      const BackendServer& backend,
      const Request& request,
      std::chrono::milliseconds timeout = std::chrono::milliseconds(5000));

  // Simple HTTP client for health checks
  static bool checkHealth(const BackendServer& backend,
                          std::chrono::milliseconds timeout = std::chrono::milliseconds(1000));
};

} // namespace learn_meta