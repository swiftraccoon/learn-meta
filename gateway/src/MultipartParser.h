#pragma once

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include <folly/io/IOBuf.h>
#include <glog/logging.h>

namespace learn_meta {

/**
 * Multipart/form-data parser for handling SDRTrunk uploads
 *
 * Implements RFC 2388 compliant parsing of multipart data
 * Handles both text fields and binary file uploads
 */
class MultipartParser {
 public:
  struct Part {
    std::string name;
    std::string filename;
    std::string contentType;
    std::unique_ptr<folly::IOBuf> data;

    // Helper methods
    std::string getDataAsString() const {
      if (!data) return "";
      return std::string(reinterpret_cast<const char*>(data->data()), data->length());
    }

    size_t getSize() const {
      return data ? data->computeChainDataLength() : 0;
    }
  };

  using Parts = std::unordered_map<std::string, Part>;

  /**
   * Parse multipart data from an IOBuf chain
   * @param contentType The Content-Type header value (must contain boundary)
   * @param body The request body containing multipart data
   * @return Parsed parts keyed by field name
   */
  static Parts parse(const std::string& contentType,
                     const std::unique_ptr<folly::IOBuf>& body);

  /**
   * Extract boundary from Content-Type header
   * @param contentType The Content-Type header value
   * @return The boundary string, or empty if not found
   */
  static std::string extractBoundary(const std::string& contentType);

  /**
   * Save uploaded file to disk
   * @param part The file part to save
   * @param directory The directory to save to
   * @param filename Optional custom filename (uses part.filename if empty)
   * @return The full path to the saved file, or empty on error
   */
  static std::string saveFile(const Part& part,
                              const std::string& directory,
                              const std::string& filename = "");

 private:
  // Parse a single part from the data
  static bool parsePart(const std::string& partData, Part& part);

  // Parse headers from a part
  static void parseHeaders(const std::string& headers, Part& part);

  // Extract field name from Content-Disposition header
  static std::string extractFieldName(const std::string& disposition);

  // Extract filename from Content-Disposition header
  static std::string extractFilename(const std::string& disposition);

  // Split data by boundary
  static std::vector<std::string> splitByBoundary(const std::string& data,
                                                  const std::string& boundary);
};

} // namespace learn_meta