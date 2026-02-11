#pragma once

#include <memory>
#include <string>
#include <vector>
#include <pqxx/pqxx>
#include <folly/Synchronized.h>
#include <glog/logging.h>

namespace learn_meta {

/**
 * Database connection pool for PostgreSQL
 *
 * Features:
 * - Connection pooling
 * - Automatic reconnection
 * - Prepared statements
 * - Transaction support
 */
class DatabaseConnection {
 public:
  struct Config {
    std::string host = "localhost";
    int port = 5433;  // Our PostgreSQL container port
    std::string database = "sdrtrunk";
    std::string user = "postgres";
    std::string password = "password";
    size_t poolSize = 10;
  };

  struct RadioCallRecord {
    std::string apiKey;
    std::string systemId;
    int64_t timestamp;
    std::string audioFilename;
    std::string audioContentType;
    int audioSize;
    std::string audioPath;
    int64_t frequency;
    int talkgroup;
    int source;
    std::string systemLabel;
    std::string talkgroupLabel;
    std::string talkgroupGroup;
    std::string talkgroupTag;
    std::string talkerAlias;
    std::string patches;  // JSON string
    std::string frequencies;  // JSON string
    std::string sources;  // JSON string
    std::string metadata;  // JSON string
    bool testMode = false;
  };

  explicit DatabaseConnection(const Config& config);
  ~DatabaseConnection();

  // Connection management
  bool connect();
  bool isConnected() const;
  void disconnect();

  // Radio call operations
  bool insertRadioCall(const RadioCallRecord& record);
  std::vector<RadioCallRecord> getRecentCalls(int limit = 100);
  bool updateCallProcessingStatus(int callId, bool processed, const std::string& errorMessage = "");

  // Check if a call already exists (duplicate detection)
  bool checkDuplicateCall(const std::string& systemId, int64_t timestamp, int talkgroup);

  // Statistics operations
  struct CallStatistics {
    int64_t totalCalls;
    int64_t callsToday;
    int64_t callsThisWeek;
    int64_t callsThisMonth;
    std::map<std::string, int64_t> callsBySystem;
    std::map<int, int64_t> callsByTalkgroup;
  };

  CallStatistics getStatistics();

  // Health check
  bool checkHealth();

  // Expose connection for direct queries (e.g., API key validation)
  std::unique_ptr<pqxx::connection> getConnectionForQuery() { return getConnection(); }
  void returnConnectionForQuery(std::unique_ptr<pqxx::connection> conn) { returnConnection(std::move(conn)); }

 private:
  Config config_;
  mutable folly::Synchronized<std::vector<std::unique_ptr<pqxx::connection>>> connectionPool_;
  std::atomic<bool> connected_{false};

  // Get a connection from the pool
  std::unique_ptr<pqxx::connection> getConnection();
  void returnConnection(std::unique_ptr<pqxx::connection> conn);

  // Initialize prepared statements
  void prepareStatements(pqxx::connection& conn);

  // Retry logic for database operations
  template<typename Func>
  bool executeWithRetry(Func&& func, int maxRetries = 3);
};

} // namespace learn_meta