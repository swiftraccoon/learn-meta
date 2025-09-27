#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <cpr/cpr.h>
#include <folly/Format.h>
#include <glog/logging.h>
#include <gflags/gflags.h>

DEFINE_string(gateway_url, "http://localhost:8080", "Gateway URL");
DEFINE_string(api_key, "sk_test_1234567890abcdefghijklmnopqrstuvwxyz", "API key for authentication");
DEFINE_string(test_audio_file, "tests/fixtures/test_call.wav", "Test audio file");
DEFINE_bool(verbose, false, "Verbose output");

namespace learn_meta {
namespace test {

struct TestCase {
  std::string name;
  std::function<bool()> test;
};

class SDRTrunkTester {
 public:
  SDRTrunkTester() {
    initializeTests();
  }

  bool runAllTests() {
    int passed = 0;
    int failed = 0;

    for (const auto& test : tests_) {
      LOG(INFO) << "Running test: " << test.name;

      try {
        if (test.test()) {
          LOG(INFO) << "  ✓ PASSED: " << test.name;
          passed++;
        } else {
          LOG(ERROR) << "  ✗ FAILED: " << test.name;
          failed++;
        }
      } catch (const std::exception& e) {
        LOG(ERROR) << "  ✗ EXCEPTION: " << test.name << " - " << e.what();
        failed++;
      }
    }

    LOG(INFO) << folly::sformat("\nTest Results: {} passed, {} failed", passed, failed);
    return failed == 0;
  }

 private:
  std::vector<TestCase> tests_;

  void initializeTests() {
    tests_ = {
      {"Health Check", [this]() { return testHealthCheck(); }},
      {"Upload Call - Basic", [this]() { return testBasicUpload(); }},
      {"Upload Call - With Audio", [this]() { return testAudioUpload(); }},
      {"Upload Call - Missing Auth", [this]() { return testMissingAuth(); }},
      {"Upload Call - Invalid Auth", [this]() { return testInvalidAuth(); }},
      {"Upload Call - Large File", [this]() { return testLargeFile(); }},
      {"Upload Call - Malformed Data", [this]() { return testMalformedData(); }},
    };
  }

  bool testHealthCheck() {
    auto response = cpr::Get(
        cpr::Url{FLAGS_gateway_url + "/health"},
        cpr::Timeout{3000}
    );

    if (FLAGS_verbose) {
      LOG(INFO) << "Health check response: " << response.text;
    }

    return response.status_code == 200 &&
           response.text.find("healthy") != std::string::npos;
  }

  bool testBasicUpload() {
    auto response = cpr::Post(
        cpr::Url{FLAGS_gateway_url + "/api/call-upload"},
        cpr::Header{{"Authorization", "Bearer " + FLAGS_api_key}},
        cpr::Multipart{
            {"system_id", "test-system"},
            {"timestamp", std::to_string(std::time(nullptr))},
            {"frequency", "850000000"},
            {"talkgroup", "1234"},
            {"source", "5678"},
            {"system_label", "Test System"},
            {"talkgroup_label", "Test Talkgroup"},
        },
        cpr::Timeout{5000}
    );

    if (FLAGS_verbose) {
      LOG(INFO) << "Basic upload response: " << response.text;
    }

    return response.status_code == 200 &&
           response.text.find("received") != std::string::npos;
  }

  bool testAudioUpload() {
    // Create a small test WAV file if it doesn't exist
    std::string testFile = "/tmp/test_audio.wav";
    if (!createTestWavFile(testFile)) {
      LOG(ERROR) << "Failed to create test WAV file";
      return false;
    }

    auto response = cpr::Post(
        cpr::Url{FLAGS_gateway_url + "/api/call-upload"},
        cpr::Header{{"Authorization", "Bearer " + FLAGS_api_key}},
        cpr::Multipart{
            {"system_id", "test-system"},
            {"timestamp", std::to_string(std::time(nullptr))},
            {"frequency", "850000000"},
            {"talkgroup", "1234"},
            {"audio", cpr::File{testFile}},
        },
        cpr::Timeout{10000}
    );

    if (FLAGS_verbose) {
      LOG(INFO) << "Audio upload response: " << response.text;
    }

    return response.status_code == 200 &&
           response.text.find("audioPath") != std::string::npos;
  }

  bool testMissingAuth() {
    auto response = cpr::Post(
        cpr::Url{FLAGS_gateway_url + "/api/call-upload"},
        cpr::Multipart{
            {"system_id", "test-system"},
        },
        cpr::Timeout{5000}
    );

    return response.status_code == 401;
  }

  bool testInvalidAuth() {
    auto response = cpr::Post(
        cpr::Url{FLAGS_gateway_url + "/api/call-upload"},
        cpr::Header{{"Authorization", "Bearer invalid_key"}},
        cpr::Multipart{
            {"system_id", "test-system"},
        },
        cpr::Timeout{5000}
    );

    return response.status_code == 401;
  }

  bool testLargeFile() {
    // Create a large test file (11MB, over the 10MB limit)
    std::string largeFile = "/tmp/large_test.bin";
    std::ofstream ofs(largeFile, std::ios::binary);
    std::vector<char> buffer(11 * 1024 * 1024, 'X');
    ofs.write(buffer.data(), buffer.size());
    ofs.close();

    auto response = cpr::Post(
        cpr::Url{FLAGS_gateway_url + "/api/call-upload"},
        cpr::Header{{"Authorization", "Bearer " + FLAGS_api_key}},
        cpr::Multipart{
            {"system_id", "test-system"},
            {"audio", cpr::File{largeFile}},
        },
        cpr::Timeout{10000}
    );

    // Clean up
    std::remove(largeFile.c_str());

    return response.status_code == 413;  // Payload Too Large
  }

  bool testMalformedData() {
    auto response = cpr::Post(
        cpr::Url{FLAGS_gateway_url + "/api/call-upload"},
        cpr::Header{
            {"Authorization", "Bearer " + FLAGS_api_key},
            {"Content-Type", "application/json"}  // Wrong content type
        },
        cpr::Body{"{\"invalid\": \"json\"}"},
        cpr::Timeout{5000}
    );

    // Should handle gracefully, likely returning 400 or processing as empty multipart
    return response.status_code >= 400 && response.status_code < 500;
  }

  bool createTestWavFile(const std::string& filename) {
    // Create a minimal WAV file header
    struct WavHeader {
      char riff[4] = {'R', 'I', 'F', 'F'};
      uint32_t fileSize = 36 + 44100;  // Header + 1 second of audio
      char wave[4] = {'W', 'A', 'V', 'E'};
      char fmt[4] = {'f', 'm', 't', ' '};
      uint32_t fmtSize = 16;
      uint16_t audioFormat = 1;  // PCM
      uint16_t channels = 1;
      uint32_t sampleRate = 44100;
      uint32_t byteRate = 44100 * 2;
      uint16_t blockAlign = 2;
      uint16_t bitsPerSample = 16;
      char data[4] = {'d', 'a', 't', 'a'};
      uint32_t dataSize = 44100 * 2;
    } header;

    std::ofstream file(filename, std::ios::binary);
    if (!file.is_open()) {
      return false;
    }

    // Write header
    file.write(reinterpret_cast<const char*>(&header), sizeof(header));

    // Write 1 second of silence
    std::vector<int16_t> silence(44100, 0);
    file.write(reinterpret_cast<const char*>(silence.data()), silence.size() * 2);

    file.close();
    return true;
  }
};

} // namespace test
} // namespace learn_meta

int main(int argc, char* argv[]) {
  google::InitGoogleLogging(argv[0]);
  gflags::ParseCommandLineFlags(&argc, &argv, true);

  learn_meta::test::SDRTrunkTester tester;
  bool success = tester.runAllTests();

  return success ? 0 : 1;
}