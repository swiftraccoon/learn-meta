#include "HttpBridge.h"
#include "RadioServiceHandler.h"
#include "DatabaseConnection.h"
#include <glog/logging.h>
#include <signal.h>
#include <memory>
#include <thread>

using namespace radio::cpp2;

// Global pointer for signal handling
std::unique_ptr<HttpBridge> g_server;

void signalHandler(int signal) {
    LOG(INFO) << "Received signal " << signal << ", shutting down...";
    if (g_server) {
        g_server->stop();
        g_server.reset();
    }
    exit(0);
}

int main(int argc, char* argv[]) {
    // Initialize Google logging
    google::InitGoogleLogging(argv[0]);
    google::InstallFailureSignalHandler();

    // Set up signal handlers
    signal(SIGINT, signalHandler);
    signal(SIGTERM, signalHandler);

    try {
        LOG(INFO) << "Starting C++ Radio Service with fbthrift...";

        // Database connection string (same as Go implementation)
        std::string dbConnectionString = "postgresql://postgres:password@localhost:5433/sdrtrunk";

        // Create database connection
        auto dbConnection = std::make_shared<DatabaseConnection>(dbConnectionString);
        if (!dbConnection->connect()) {
            LOG(ERROR) << "Failed to connect to database: " << dbConnection->getError();
            return 1;
        }

        LOG(INFO) << "Connected to PostgreSQL database";

        // Create Thrift service handler
        auto serviceHandler = std::make_shared<RadioServiceHandler>(dbConnection);

        // Create HTTP bridge
        g_server = std::make_unique<HttpBridge>(serviceHandler);

        // Start HTTP server on port 8002 (C++ implementation port)
        uint16_t port = 8002;
        g_server->start(port);

        LOG(INFO) << "C++ Radio Service started on port " << port;
        LOG(INFO) << "Available endpoints:";
        LOG(INFO) << "  POST /api/process - Process radio call uploads";
        LOG(INFO) << "  GET  /health     - Health check";
        LOG(INFO) << "  GET  /stats      - Call statistics";
        LOG(INFO) << "  GET  /api/calls/recent - Recent calls";

        // Keep main thread alive
        while (true) {
            std::this_thread::sleep_for(std::chrono::seconds(1));
        }

    } catch (const std::exception& e) {
        LOG(ERROR) << "Fatal error: " << e.what();
        return 1;
    }

    return 0;
}