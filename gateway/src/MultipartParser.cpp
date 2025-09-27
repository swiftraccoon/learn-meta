#include "MultipartParser.h"

#include <folly/Format.h>
#include <folly/String.h>
#include <folly/FileUtil.h>
#include <boost/algorithm/string.hpp>
#include <filesystem>
#include <fstream>
#include <regex>

namespace learn_meta {

MultipartParser::Parts MultipartParser::parse(
    const std::string& contentType,
    const std::unique_ptr<folly::IOBuf>& body) {

  Parts parts;

  if (!body) {
    LOG(WARNING) << "Empty body provided to multipart parser";
    return parts;
  }

  // Extract boundary from Content-Type
  LOG(INFO) << "MultipartParser: Content-Type: " << contentType;
  std::string boundary = extractBoundary(contentType);
  if (boundary.empty()) {
    LOG(ERROR) << "No boundary found in Content-Type: " << contentType;
    return parts;
  }
  LOG(INFO) << "MultipartParser: Extracted boundary: '" << boundary << "'";

  // Convert IOBuf to string for easier parsing
  // TODO: Optimize for large files by streaming
  std::string data;
  data.reserve(body->computeChainDataLength());
  for (auto& buf : *body) {
    data.append(reinterpret_cast<const char*>(buf.data()), buf.size());
  }

  // Split by boundary
  LOG(INFO) << "MultipartParser: Body size: " << data.size() << " bytes";
  auto partStrings = splitByBoundary(data, boundary);
  LOG(INFO) << "MultipartParser: Found " << partStrings.size() << " parts";

  for (size_t i = 0; i < partStrings.size(); ++i) {
    const auto& partStr = partStrings[i];
    LOG(INFO) << "MultipartParser: Parsing part " << i << ", size: " << partStr.size();
    Part part;
    if (parsePart(partStr, part)) {
      if (!part.name.empty()) {
        LOG(INFO) << "MultipartParser: Found field '" << part.name << "' with "
                  << (part.data ? part.data->computeChainDataLength() : 0) << " bytes";
        parts[part.name] = std::move(part);
      } else {
        LOG(WARNING) << "MultipartParser: Part " << i << " has no name";
      }
    } else {
      LOG(WARNING) << "MultipartParser: Failed to parse part " << i;
    }
  }

  LOG(INFO) << folly::sformat("Parsed {} multipart parts", parts.size());
  return parts;
}

std::string MultipartParser::extractBoundary(const std::string& contentType) {
  LOG(INFO) << "extractBoundary: Searching in: '" << contentType << "'";
  std::regex boundaryRegex("boundary=([^;\\s]+)");
  std::smatch match;

  if (std::regex_search(contentType, match, boundaryRegex)) {
    std::string boundary = match[1];
    LOG(INFO) << "extractBoundary: Found raw boundary: '" << boundary << "'";
    // Remove quotes if present
    if (!boundary.empty() && boundary.front() == '"' && boundary.back() == '"') {
      boundary = boundary.substr(1, boundary.size() - 2);
      LOG(INFO) << "extractBoundary: After removing quotes: '" << boundary << "'";
    }
    return boundary;
  }

  LOG(WARNING) << "extractBoundary: No boundary found";
  return "";
}

std::string MultipartParser::saveFile(const Part& part,
                                      const std::string& directory,
                                      const std::string& filename) {
  if (!part.data) {
    LOG(WARNING) << "Cannot save empty file";
    return "";
  }

  // Create directory if it doesn't exist
  std::filesystem::path dirPath(directory);
  if (!std::filesystem::exists(dirPath)) {
    try {
      std::filesystem::create_directories(dirPath);
    } catch (const std::exception& e) {
      LOG(ERROR) << "Failed to create directory " << directory << ": " << e.what();
      return "";
    }
  }

  // Determine filename
  std::string saveFilename = filename.empty() ? part.filename : filename;
  if (saveFilename.empty()) {
    saveFilename = folly::sformat("upload_{}", std::time(nullptr));
  }

  // Sanitize filename (remove path components)
  size_t lastSlash = saveFilename.find_last_of("/\\");
  if (lastSlash != std::string::npos) {
    saveFilename = saveFilename.substr(lastSlash + 1);
  }

  // Build full path
  std::filesystem::path fullPath = dirPath / saveFilename;

  try {
    // Write file
    std::ofstream file(fullPath, std::ios::binary);
    if (!file) {
      LOG(ERROR) << "Failed to open file for writing: " << fullPath;
      return "";
    }

    for (auto& buf : *part.data) {
      file.write(reinterpret_cast<const char*>(buf.data()), buf.size());
    }

    file.close();

    LOG(INFO) << folly::sformat("Saved file: {} ({} bytes)",
                                fullPath.string(), part.getSize());
    return fullPath.string();

  } catch (const std::exception& e) {
    LOG(ERROR) << "Failed to save file: " << e.what();
    return "";
  }
}

bool MultipartParser::parsePart(const std::string& partData, Part& part) {
  if (partData.empty()) {
    LOG(WARNING) << "parsePart: Empty part data";
    return false;
  }
  LOG(INFO) << "parsePart: Parsing " << partData.size() << " bytes";

  // Find the double CRLF that separates headers from body
  size_t headerEnd = partData.find("\r\n\r\n");
  if (headerEnd == std::string::npos) {
    // Try with just LF
    headerEnd = partData.find("\n\n");
    if (headerEnd == std::string::npos) {
      return false;
    }
    headerEnd += 2;
  } else {
    headerEnd += 4;
  }

  // Parse headers
  std::string headers = partData.substr(0, headerEnd);
  parseHeaders(headers, part);

  // Extract body
  if (headerEnd < partData.size()) {
    std::string bodyData = partData.substr(headerEnd);

    // Remove trailing CRLF if present
    if (bodyData.size() >= 2 &&
        bodyData[bodyData.size() - 2] == '\r' &&
        bodyData[bodyData.size() - 1] == '\n') {
      bodyData.resize(bodyData.size() - 2);
    } else if (!bodyData.empty() && bodyData.back() == '\n') {
      bodyData.pop_back();
    }

    if (!bodyData.empty()) {
      part.data = folly::IOBuf::copyBuffer(bodyData);
    }
  }

  return true;
}

void MultipartParser::parseHeaders(const std::string& headers, Part& part) {
  LOG(INFO) << "parseHeaders: Parsing headers (" << headers.size() << " bytes)";
  std::vector<std::string> lines;
  boost::split(lines, headers, boost::is_any_of("\r\n"));
  LOG(INFO) << "parseHeaders: Found " << lines.size() << " header lines";

  for (const auto& line : lines) {
    if (line.empty()) continue;

    size_t colonPos = line.find(':');
    if (colonPos == std::string::npos) continue;

    std::string headerName = line.substr(0, colonPos);
    std::string headerValue = line.substr(colonPos + 1);
    boost::trim(headerName);
    boost::trim(headerValue);

    if (boost::iequals(headerName, "Content-Disposition")) {
      part.name = extractFieldName(headerValue);
      part.filename = extractFilename(headerValue);
    } else if (boost::iequals(headerName, "Content-Type")) {
      part.contentType = headerValue;
    }
  }
}

std::string MultipartParser::extractFieldName(const std::string& disposition) {
  std::regex nameRegex("name=\"([^\"]+)\"");
  std::smatch match;

  if (std::regex_search(disposition, match, nameRegex)) {
    return match[1];
  }

  // Try without quotes
  std::regex nameRegex2("name=([^;\\s]+)");
  if (std::regex_search(disposition, match, nameRegex2)) {
    return match[1];
  }

  return "";
}

std::string MultipartParser::extractFilename(const std::string& disposition) {
  std::regex filenameRegex("filename=\"([^\"]+)\"");
  std::smatch match;

  if (std::regex_search(disposition, match, filenameRegex)) {
    return match[1];
  }

  // Try without quotes
  std::regex filenameRegex2("filename=([^;\\s]+)");
  if (std::regex_search(disposition, match, filenameRegex2)) {
    return match[1];
  }

  return "";
}

std::vector<std::string> MultipartParser::splitByBoundary(
    const std::string& data, const std::string& boundary) {

  std::vector<std::string> parts;
  std::string delimiter = "--" + boundary;
  std::string endDelimiter = "--" + boundary + "--";

  LOG(INFO) << "splitByBoundary: Looking for delimiter: '" << delimiter << "'";

  size_t start = 0;
  size_t pos = data.find(delimiter, start);

  while (pos != std::string::npos) {
    // Skip the delimiter itself
    start = pos + delimiter.length();

    // Skip CRLF after delimiter
    if (start < data.size() && data[start] == '\r') start++;
    if (start < data.size() && data[start] == '\n') start++;

    // Find next delimiter
    size_t nextPos = data.find(delimiter, start);

    if (nextPos != std::string::npos) {
      std::string part = data.substr(start, nextPos - start);

      // Check if this is the end delimiter
      if (data.substr(nextPos, endDelimiter.length()) == endDelimiter) {
        if (!part.empty()) {
          parts.push_back(part);
        }
        break;
      }

      if (!part.empty()) {
        parts.push_back(part);
      }
    } else {
      // Last part
      std::string part = data.substr(start);
      if (!part.empty()) {
        parts.push_back(part);
      }
      break;
    }

    pos = nextPos;
  }

  return parts;
}

} // namespace learn_meta