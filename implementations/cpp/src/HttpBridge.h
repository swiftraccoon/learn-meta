#pragma once

#include "RadioServiceHandler.h"
#include "MultipartParser.h"
#include <folly/io/async/EventBase.h>
#include <folly/io/async/EventBaseManager.h>
#include <proxygen/httpserver/HTTPServer.h>
#include <proxygen/httpserver/RequestHandler.h>
#include <proxygen/httpserver/RequestHandlerFactory.h>
#include <memory>

namespace radio::cpp2 {

class HttpBridge {
public:
    explicit HttpBridge(std::shared_ptr<RadioServiceHandler> handler);
    ~HttpBridge();

    void start(uint16_t port);
    void stop();

private:
    std::shared_ptr<RadioServiceHandler> handler_;
    std::unique_ptr<proxygen::HTTPServer> server_;
    bool running_;
};

// Request handler for processing HTTP requests
class RadioRequestHandler : public proxygen::RequestHandler {
public:
    explicit RadioRequestHandler(std::shared_ptr<RadioServiceHandler> handler);

    void onRequest(std::unique_ptr<proxygen::HTTPMessage> headers) noexcept override;
    void onBody(std::unique_ptr<folly::IOBuf> body) noexcept override;
    void onEOM() noexcept override;
    void onUpgrade(proxygen::UpgradeProtocol proto) noexcept override;
    void requestComplete() noexcept override;
    void onError(proxygen::ProxygenError err) noexcept override;

private:
    std::shared_ptr<RadioServiceHandler> handler_;
    std::unique_ptr<proxygen::HTTPMessage> request_;
    std::unique_ptr<folly::IOBuf> body_;
    std::string path_;
    std::string method_;

    void handleProcessCall();
    void handleHealthCheck();
    void handleStats();
    void handleRecentCalls();
    void sendJsonResponse(int status, const std::string& json);
    void sendErrorResponse(int status, const std::string& message);

    // Convert multipart form data to RadioCall
    std::unique_ptr<RadioCall> parseMultipartToRadioCall(const std::string& contentType, const std::string& body);

    // Convert JSON to RadioCall (for gateway requests)
    std::unique_ptr<RadioCall> parseJsonToRadioCall(const std::string& json);

    // Convert Thrift objects to JSON
    std::string radioCallToJson(const RadioCall& call);
    std::string uploadResponseToJson(const UploadResponse& response);
    std::string callStatsToJson(const CallStats& stats);
    std::string healthStatusToJson(const HealthStatus& health);
};

// Request handler factory
class RadioRequestHandlerFactory : public proxygen::RequestHandlerFactory {
public:
    explicit RadioRequestHandlerFactory(std::shared_ptr<RadioServiceHandler> handler);

    void onServerStart(folly::EventBase* evb) noexcept override;
    void onServerStop() noexcept override;
    proxygen::RequestHandler* onRequest(
        proxygen::RequestHandler* handler,
        proxygen::HTTPMessage* msg) noexcept override;

private:
    std::shared_ptr<RadioServiceHandler> handler_;
};

} // namespace radio::cpp2