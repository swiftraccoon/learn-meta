#include "BackendRouter.h"

#include <random>
#include <algorithm>
#include <curl/curl.h>
#include <folly/Random.h>
#include <folly/Format.h>
#include <folly/executors/GlobalExecutor.h>
#include <folly/futures/Future.h>
#include <glog/logging.h>

namespace learn_meta {

BackendRouter::BackendRouter(const Config& config)
    : config_(config) {
  LOG(INFO) << "Initialized backend router with strategy: "
            << static_cast<int>(config.strategy);
}

BackendRouter::~BackendRouter() {
  // Clean up any resources
}

void BackendRouter::addBackend(const std::string& name,
                               const std::string& host,
                               int port) {
  BackendServer backend;
  backend.name = name;
  backend.host = host;
  backend.port = port;
  backend.healthy = true;
  backend.lastHealthCheck = std::chrono::steady_clock::now();

  backends_.push_back(backend);
  requestsByBackend_[name] = 0;

  LOG(INFO) << folly::sformat("Added backend: {} at {}:{}",
                               name, host, port);
}

void BackendRouter::removeBackend(const std::string& name) {
  auto it = std::remove_if(backends_.begin(), backends_.end(),
                           [&name](const BackendServer& b) {
                             return b.name == name;
                           });

  if (it != backends_.end()) {
    backends_.erase(it, backends_.end());
    requestsByBackend_.erase(name);
    LOG(INFO) << "Removed backend: " << name;
  }
}

BackendServer* BackendRouter::getNextBackend() {
  totalRequests_++;

  switch (config_.strategy) {
    case RoutingStrategy::ROUND_ROBIN:
      return selectByRoundRobin();
    case RoutingStrategy::RANDOM:
      return selectByRandom();
    case RoutingStrategy::LEAST_CONN:
      return selectByLeastConn();
    case RoutingStrategy::STICKY:
      // TODO: Implement sticky sessions
      return selectByRoundRobin();
    default:
      return selectByRoundRobin();
  }
}

BackendServer* BackendRouter::getBackend(const std::string& name) {
  for (auto& backend : backends_) {
    if (backend.name == name) {
      return &backend;
    }
  }
  return nullptr;
}

void BackendRouter::setBackendHealth(const std::string& name, bool healthy) {
  auto* backend = getBackend(name);
  if (backend) {
    backend->healthy = healthy;
    backend->lastHealthCheck = std::chrono::steady_clock::now();
    LOG(INFO) << folly::sformat("Backend {} marked as {}",
                                 name, healthy ? "healthy" : "unhealthy");
  }
}

std::vector<BackendServer> BackendRouter::getBackends() const {
  return backends_;
}

BackendServer* BackendRouter::routeByPath(const std::string& path) {
  // Check if we have a specific route for this path
  for (const auto& [pattern, backendName] : pathRoutes_) {
    if (path.find(pattern) == 0) {
      return getBackend(backendName);
    }
  }

  // Fall back to default routing strategy
  return getNextBackend();
}

BackendRouter::Stats BackendRouter::getStats() const {
  Stats stats;
  stats.totalRequests = totalRequests_.load();
  stats.failedRequests = failedRequests_.load();

  for (const auto& [name, count] : requestsByBackend_) {
    stats.requestsByBackend[name] = count.load();
  }

  return stats;
}

void BackendRouter::performHealthChecks() {
  for (auto& backend : backends_) {
    auto now = std::chrono::steady_clock::now();
    auto timeSinceLastCheck = std::chrono::duration_cast<std::chrono::seconds>(
        now - backend.lastHealthCheck);

    if (timeSinceLastCheck >= config_.healthCheckInterval) {
      // Perform health check
      bool isHealthy = BackendClient::checkHealth(backend, config_.requestTimeout);
      setBackendHealth(backend.name, isHealthy);
    }
  }
}

BackendServer* BackendRouter::selectByRoundRobin() {
  if (backends_.empty()) {
    return nullptr;
  }

  // Find healthy backends
  std::vector<BackendServer*> healthyBackends;
  for (auto& backend : backends_) {
    if (backend.healthy) {
      healthyBackends.push_back(&backend);
    }
  }

  if (healthyBackends.empty()) {
    LOG(WARNING) << "No healthy backends available";
    failedRequests_++;
    return nullptr;
  }

  // Round-robin through healthy backends
  size_t index = roundRobinIndex_.fetch_add(1) % healthyBackends.size();
  auto* selected = healthyBackends[index];
  requestsByBackend_[selected->name]++;

  return selected;
}

BackendServer* BackendRouter::selectByRandom() {
  if (backends_.empty()) {
    return nullptr;
  }

  // Find healthy backends
  std::vector<BackendServer*> healthyBackends;
  for (auto& backend : backends_) {
    if (backend.healthy) {
      healthyBackends.push_back(&backend);
    }
  }

  if (healthyBackends.empty()) {
    LOG(WARNING) << "No healthy backends available";
    failedRequests_++;
    return nullptr;
  }

  // Random selection
  size_t index = folly::Random::rand32() % healthyBackends.size();
  auto* selected = healthyBackends[index];
  requestsByBackend_[selected->name]++;

  return selected;
}

BackendServer* BackendRouter::selectByLeastConn() {
  if (backends_.empty()) {
    return nullptr;
  }

  // Find healthy backend with least connections
  BackendServer* selected = nullptr;
  size_t minRequests = std::numeric_limits<size_t>::max();

  for (auto& backend : backends_) {
    if (!backend.healthy) {
      continue;
    }

    size_t requests = requestsByBackend_[backend.name].load();
    if (requests < minRequests) {
      minRequests = requests;
      selected = &backend;
    }
  }

  if (!selected) {
    LOG(WARNING) << "No healthy backends available";
    failedRequests_++;
    return nullptr;
  }

  requestsByBackend_[selected->name]++;
  return selected;
}

// BackendClient implementation
folly::Future<BackendClient::Response> BackendClient::forwardRequest(
    const BackendServer& backend,
    Request request,
    std::chrono::milliseconds timeout) {

  return folly::via(folly::getGlobalCPUExecutor().get())
      .thenValue([backend, request = std::move(request), timeout](auto&&) mutable -> Response {
        Response response;

        // Use curl for simplicity (in production, would use Proxygen HTTPClient)
        CURL* curl = curl_easy_init();
        if (!curl) {
          LOG(ERROR) << "Failed to initialize curl";
          response.statusCode = 500;
          response.statusMessage = "Internal Server Error";
          return response;
        }

        // Build URL
        std::string url = folly::sformat("http://{}:{}{}",
                                          backend.host, backend.port, request.path);

        // Setup response buffer
        std::string responseBody;
        std::string responseHeaders;

        curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
        curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, timeout.count());

        // Set HTTP method
        if (request.method == "POST") {
          curl_easy_setopt(curl, CURLOPT_POST, 1L);
        } else if (request.method == "GET") {
          curl_easy_setopt(curl, CURLOPT_HTTPGET, 1L);
        }

        // Set request body if present
        std::string bodyStr;
        if (request.body) {
          bodyStr = request.body->moveToFbString().toStdString();
          curl_easy_setopt(curl, CURLOPT_POSTFIELDS, bodyStr.c_str());
          curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, bodyStr.length());
        }

        // Set headers
        struct curl_slist* headers = nullptr;
        for (const auto& [name, value] : request.headers) {
          std::string header = folly::sformat("{}: {}", name, value);
          headers = curl_slist_append(headers, header.c_str());
        }
        if (headers) {
          curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
        }

        // Setup callbacks
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION,
                        +[](char* ptr, size_t size, size_t nmemb, void* userdata) -> size_t {
                          std::string* str = static_cast<std::string*>(userdata);
                          str->append(ptr, size * nmemb);
                          return size * nmemb;
                        });
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &responseBody);

        // Perform request
        CURLcode res = curl_easy_perform(curl);

        if (res != CURLE_OK) {
          LOG(ERROR) << folly::sformat("curl_easy_perform() failed: {}", curl_easy_strerror(res));
          response.statusCode = 502;
          response.statusMessage = "Bad Gateway";
        } else {
          long httpCode = 0;
          curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &httpCode);
          response.statusCode = static_cast<int>(httpCode);
          response.statusMessage = "OK";
          response.body = folly::IOBuf::copyBuffer(responseBody);
        }

        // Cleanup
        if (headers) {
          curl_slist_free_all(headers);
        }
        curl_easy_cleanup(curl);

        LOG(INFO) << folly::sformat("Forwarded {} {} to backend {} at {}:{} - Status: {}",
                                    request.method, request.path,
                                    backend.name, backend.host, backend.port,
                                    response.statusCode);

        return response;
      });
}

bool BackendClient::checkHealth(const BackendServer& backend,
                                std::chrono::milliseconds timeout) {
  CURL* curl = curl_easy_init();
  if (!curl) {
    LOG(ERROR) << "Failed to initialize curl for health check";
    return false;
  }

  // Build health check URL
  std::string url = folly::sformat("http://{}:{}/health",
                                    backend.host, backend.port);

  // Setup curl options
  curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
  curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, timeout.count());
  curl_easy_setopt(curl, CURLOPT_NOBODY, 1L); // HEAD request

  // We don't need the response body for health check
  curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION,
                   +[](char*, size_t size, size_t nmemb, void*) -> size_t {
                     return size * nmemb; // Discard data
                   });

  // Perform request
  CURLcode res = curl_easy_perform(curl);

  bool healthy = false;
  if (res == CURLE_OK) {
    long httpCode = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &httpCode);
    healthy = (httpCode == 200);

    if (!healthy) {
      LOG(WARNING) << folly::sformat("Backend {} health check returned status: {}",
                                      backend.name, httpCode);
    }
  } else {
    LOG(WARNING) << folly::sformat("Backend {} health check failed: {}",
                                    backend.name, curl_easy_strerror(res));
  }

  curl_easy_cleanup(curl);

  LOG(INFO) << folly::sformat("Health check for backend {} at {}:{} - {}",
                               backend.name, backend.host, backend.port,
                               healthy ? "healthy" : "unhealthy");

  return healthy;
}

} // namespace learn_meta