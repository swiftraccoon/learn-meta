#include "DatabaseConnection.h"

#include <folly/Format.h>
#include <folly/json.h>
#include <folly/Conv.h>
#include <chrono>
#include <thread>

namespace learn_meta {

DatabaseConnection::DatabaseConnection(const Config& config)
    : config_(config) {
  LOG(INFO) << folly::sformat("Initializing database connection pool with {} connections",
                               config.poolSize);
}

DatabaseConnection::~DatabaseConnection() {
  disconnect();
}

bool DatabaseConnection::connect() {
  try {
    auto connString = folly::sformat(
        "host={} port={} dbname={} user={} password={}",
        config_.host, config_.port, config_.database,
        config_.user, config_.password);

    // Create connection pool
    auto pool = connectionPool_.wlock();
    pool->clear();

    for (size_t i = 0; i < config_.poolSize; ++i) {
      auto conn = std::make_unique<pqxx::connection>(connString);
      if (!conn->is_open()) {
        LOG(ERROR) << folly::sformat("Failed to open connection {}", i);
        return false;
      }

      // Prepare statements for this connection
      prepareStatements(*conn);
      pool->push_back(std::move(conn));
    }

    connected_ = true;
    LOG(INFO) << folly::sformat("Successfully created {} database connections",
                                config_.poolSize);
    return true;

  } catch (const std::exception& e) {
    LOG(ERROR) << "Failed to connect to database: " << e.what();
    connected_ = false;
    return false;
  }
}

bool DatabaseConnection::isConnected() const {
  return connected_.load();
}

void DatabaseConnection::disconnect() {
  auto pool = connectionPool_.wlock();
  pool->clear();
  connected_ = false;
  LOG(INFO) << "Database connections closed";
}

std::unique_ptr<pqxx::connection> DatabaseConnection::getConnection() {
  auto pool = connectionPool_.wlock();
  if (pool->empty()) {
    LOG(ERROR) << "No available connections in pool";
    return nullptr;
  }

  auto conn = std::move(pool->back());
  pool->pop_back();

  // Check if connection is still valid
  if (!conn->is_open()) {
    LOG(WARNING) << "Connection is closed, attempting to reconnect";
    try {
      // In pqxx 7.x, we need to create a new connection
      auto connString = folly::sformat(
          "host={} port={} dbname={} user={} password={}",
          config_.host, config_.port, config_.database,
          config_.user, config_.password);
      conn = std::make_unique<pqxx::connection>(connString);
      prepareStatements(*conn);
    } catch (const std::exception& e) {
      LOG(ERROR) << "Failed to reconnect: " << e.what();
      return nullptr;
    }
  }

  return conn;
}

void DatabaseConnection::returnConnection(std::unique_ptr<pqxx::connection> conn) {
  if (!conn) return;

  auto pool = connectionPool_.wlock();
  pool->push_back(std::move(conn));
}

void DatabaseConnection::prepareStatements(pqxx::connection& conn) {
  try {
    conn.prepare(
        "insert_call",
        "INSERT INTO radio_calls (api_key, system_id, timestamp, "
        "audio_filename, audio_content_type, audio_size, audio_path, "
        "frequency, talkgroup, source, system_label, talkgroup_label, "
        "talkgroup_group, talkgroup_tag, talker_alias, patches, "
        "frequencies, sources, metadata, test_mode) "
        "VALUES ($1, $2, to_timestamp($3), $4, $5, $6, $7, $8, $9, $10, "
        "$11, $12, $13, $14, $15, $16, $17, $18, $19, $20) "
        "RETURNING id");

    conn.prepare(
        "get_recent_calls",
        "SELECT id, api_key, system_id, extract(epoch from timestamp)::bigint, "
        "audio_filename, audio_content_type, audio_size, audio_path, "
        "frequency, talkgroup, source, system_label, talkgroup_label, "
        "talkgroup_group, talkgroup_tag, talker_alias, patches, "
        "frequencies, sources, metadata, test_mode "
        "FROM radio_calls "
        "ORDER BY timestamp DESC "
        "LIMIT $1");

    conn.prepare(
        "update_processing_status",
        "UPDATE radio_calls "
        "SET processed = $2, processing_time = NOW(), error_message = $3 "
        "WHERE id = $1");

    conn.prepare(
        "get_statistics",
        "SELECT "
        "  (SELECT COUNT(*) FROM radio_calls) as total_calls, "
        "  (SELECT COUNT(*) FROM radio_calls WHERE DATE(timestamp) = CURRENT_DATE) as calls_today, "
        "  (SELECT COUNT(*) FROM radio_calls WHERE timestamp >= CURRENT_DATE - INTERVAL '7 days') as calls_week, "
        "  (SELECT COUNT(*) FROM radio_calls WHERE timestamp >= CURRENT_DATE - INTERVAL '30 days') as calls_month");

    conn.prepare(
        "check_duplicate",
        "SELECT COUNT(*) FROM radio_calls "
        "WHERE system_id = $1 "
        "AND timestamp = to_timestamp($2) "
        "AND talkgroup = $3");

  } catch (const std::exception& e) {
    LOG(ERROR) << "Failed to prepare statements: " << e.what();
    throw;
  }
}

bool DatabaseConnection::insertRadioCall(const RadioCallRecord& record) {
  return executeWithRetry([&]() -> bool {
    auto conn = getConnection();
    if (!conn) return false;

    try {
      pqxx::work txn(*conn);

      auto result = txn.exec_prepared(
          "insert_call",
          record.apiKey,
          record.systemId,
          record.timestamp,
          record.audioFilename,
          record.audioContentType,
          record.audioSize,
          record.audioPath,
          record.frequency,
          record.talkgroup,
          record.source,
          record.systemLabel,
          record.talkgroupLabel,
          record.talkgroupGroup,
          record.talkgroupTag,
          record.talkerAlias,
          record.patches,
          record.frequencies,
          record.sources,
          record.metadata,
          record.testMode);

      txn.commit();

      if (!result.empty()) {
        auto id = result[0][0].as<int>();
        LOG(INFO) << folly::sformat("Inserted radio call with ID: {}", id);
      }

      returnConnection(std::move(conn));
      return true;

    } catch (const std::exception& e) {
      LOG(ERROR) << "Failed to insert radio call: " << e.what();
      returnConnection(std::move(conn));
      return false;
    }
  });
}

std::vector<DatabaseConnection::RadioCallRecord>
DatabaseConnection::getRecentCalls(int limit) {
  std::vector<RadioCallRecord> calls;

  executeWithRetry([&]() -> bool {
    auto conn = getConnection();
    if (!conn) return false;

    try {
      pqxx::work txn(*conn);
      auto result = txn.exec_prepared("get_recent_calls", limit);

      for (const auto& row : result) {
        RadioCallRecord record;
        record.apiKey = row[1].as<std::string>();
        record.systemId = row[2].as<std::string>();
        record.timestamp = row[3].as<int64_t>();
        record.audioFilename = row[4].as<std::string>("");
        record.audioContentType = row[5].as<std::string>("");
        record.audioSize = row[6].as<int>(0);
        record.audioPath = row[7].as<std::string>("");
        record.frequency = row[8].as<int64_t>(0);
        record.talkgroup = row[9].as<int>(0);
        record.source = row[10].as<int>(0);
        record.systemLabel = row[11].as<std::string>("");
        record.talkgroupLabel = row[12].as<std::string>("");
        record.talkgroupGroup = row[13].as<std::string>("");
        record.talkgroupTag = row[14].as<std::string>("");
        record.talkerAlias = row[15].as<std::string>("");
        record.patches = row[16].as<std::string>("{}");
        record.frequencies = row[17].as<std::string>("[]");
        record.sources = row[18].as<std::string>("[]");
        record.metadata = row[19].as<std::string>("{}");
        record.testMode = row[20].as<bool>(false);

        calls.push_back(std::move(record));
      }

      txn.commit();
      returnConnection(std::move(conn));
      return true;

    } catch (const std::exception& e) {
      LOG(ERROR) << "Failed to get recent calls: " << e.what();
      returnConnection(std::move(conn));
      return false;
    }
  });

  return calls;
}

bool DatabaseConnection::updateCallProcessingStatus(
    int callId, bool processed, const std::string& errorMessage) {

  return executeWithRetry([&]() -> bool {
    auto conn = getConnection();
    if (!conn) return false;

    try {
      pqxx::work txn(*conn);
      txn.exec_prepared("update_processing_status", callId, processed, errorMessage);
      txn.commit();

      returnConnection(std::move(conn));
      return true;

    } catch (const std::exception& e) {
      LOG(ERROR) << folly::sformat("Failed to update call {} status: {}",
                                   callId, e.what());
      returnConnection(std::move(conn));
      return false;
    }
  });
}

DatabaseConnection::CallStatistics DatabaseConnection::getStatistics() {
  CallStatistics stats = {};

  executeWithRetry([&]() -> bool {
    auto conn = getConnection();
    if (!conn) return false;

    try {
      pqxx::work txn(*conn);

      // Get basic statistics
      auto result = txn.exec_prepared("get_statistics");
      if (!result.empty()) {
        stats.totalCalls = result[0][0].as<int64_t>(0);
        stats.callsToday = result[0][1].as<int64_t>(0);
        stats.callsThisWeek = result[0][2].as<int64_t>(0);
        stats.callsThisMonth = result[0][3].as<int64_t>(0);
      }

      // Get calls by system
      result = txn.exec(
          "SELECT system_id, COUNT(*) FROM radio_calls "
          "GROUP BY system_id");
      for (const auto& row : result) {
        stats.callsBySystem[row[0].as<std::string>()] = row[1].as<int64_t>(0);
      }

      // Get calls by talkgroup
      result = txn.exec(
          "SELECT talkgroup, COUNT(*) FROM radio_calls "
          "WHERE talkgroup IS NOT NULL "
          "GROUP BY talkgroup "
          "ORDER BY COUNT(*) DESC "
          "LIMIT 20");
      for (const auto& row : result) {
        stats.callsByTalkgroup[row[0].as<int>()] = row[1].as<int64_t>(0);
      }

      txn.commit();
      returnConnection(std::move(conn));
      return true;

    } catch (const std::exception& e) {
      LOG(ERROR) << "Failed to get statistics: " << e.what();
      returnConnection(std::move(conn));
      return false;
    }
  });

  return stats;
}

bool DatabaseConnection::checkDuplicateCall(const std::string& systemId, int64_t timestamp, int talkgroup) {
  auto conn = getConnection();
  if (!conn) return false;

  try {
    pqxx::work txn(*conn);

    // Execute the prepared statement
    auto result = txn.exec_prepared("check_duplicate", systemId, timestamp, talkgroup);

    int64_t count = 0;
    if (!result.empty()) {
      count = result[0][0].as<int64_t>(0);
    }

    txn.commit();
    returnConnection(std::move(conn));

    return count > 0;  // Returns true if duplicate exists

  } catch (const std::exception& e) {
    LOG(ERROR) << "Failed to check for duplicate call: " << e.what();
    returnConnection(std::move(conn));
    return false;  // Assume not duplicate on error to allow processing
  }
}

bool DatabaseConnection::checkHealth() {
  auto conn = getConnection();
  if (!conn) return false;

  try {
    pqxx::work txn(*conn);
    auto result = txn.exec("SELECT 1");
    txn.commit();

    returnConnection(std::move(conn));
    return !result.empty();

  } catch (const std::exception& e) {
    LOG(ERROR) << "Health check failed: " << e.what();
    returnConnection(std::move(conn));
    return false;
  }
}

template<typename Func>
bool DatabaseConnection::executeWithRetry(Func&& func, int maxRetries) {
  for (int attempt = 0; attempt < maxRetries; ++attempt) {
    if (func()) {
      return true;
    }

    if (attempt < maxRetries - 1) {
      LOG(WARNING) << folly::sformat("Operation failed, retrying ({}/{})",
                                     attempt + 1, maxRetries);
      std::this_thread::sleep_for(std::chrono::milliseconds(100 * (attempt + 1)));
    }
  }

  LOG(ERROR) << "Operation failed after all retries";
  return false;
}

} // namespace learn_meta