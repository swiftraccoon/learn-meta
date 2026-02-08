#include "MultipartParser.h"
#include <sstream>
#include <algorithm>
#include <regex>
#include <glog/logging.h>

namespace radio::cpp2 {

MultipartParser::MultipartParser(const std::string& contentType) {
    if (!extractBoundary(contentType)) {
        LOG(ERROR) << "Failed to extract boundary from content type: " << contentType;
    }
}

bool MultipartParser::parse(const std::string& body) {
    if (boundary_.empty()) {
        LOG(ERROR) << "No boundary defined";
        return false;
    }

    std::string fullBoundary = "--" + boundary_;
    std::string endBoundary = "--" + boundary_ + "--";

    // Split body by boundary
    size_t pos = 0;
    size_t found = body.find(fullBoundary, pos);

    while (found != std::string::npos) {
        // Skip the initial boundary
        pos = found + fullBoundary.length();

        // Find next boundary
        size_t nextBoundary = body.find(fullBoundary, pos);
        if (nextBoundary == std::string::npos) {
            // Check for end boundary
            nextBoundary = body.find(endBoundary, pos);
            if (nextBoundary == std::string::npos) {
                break;
            }
        }

        // Extract field data
        std::string fieldData = body.substr(pos, nextBoundary - pos);
        parseField(fieldData);

        found = nextBoundary;
    }

    return !fields_.empty();
}

std::map<std::string, std::string> MultipartParser::getFields() const {
    return fields_;
}

std::vector<MultipartField> MultipartParser::getAllFields() const {
    return allFields_;
}

bool MultipartParser::hasField(const std::string& name) const {
    return fields_.find(name) != fields_.end();
}

std::string MultipartParser::getField(const std::string& name) const {
    auto it = fields_.find(name);
    return (it != fields_.end()) ? it->second : "";
}

bool MultipartParser::extractBoundary(const std::string& contentType) {
    // Parse content-type header to extract boundary
    // Example: multipart/form-data; boundary=----WebKitFormBoundary7MA4YWxkTrZu0gW

    std::regex boundaryRegex(R"(boundary=([^;]+))");
    std::smatch match;

    if (std::regex_search(contentType, match, boundaryRegex)) {
        boundary_ = match[1].str();
        // Remove quotes if present
        if (boundary_.front() == '"' && boundary_.back() == '"') {
            boundary_ = boundary_.substr(1, boundary_.length() - 2);
        }
        return true;
    }

    return false;
}

void MultipartParser::parseField(const std::string& fieldData) {
    // Split header and content
    size_t headerEnd = fieldData.find("\r\n\r\n");
    if (headerEnd == std::string::npos) {
        headerEnd = fieldData.find("\n\n");
        if (headerEnd == std::string::npos) {
            return;
        }
        headerEnd += 2;
    } else {
        headerEnd += 4;
    }

    std::string headers = fieldData.substr(0, headerEnd);
    std::string content = fieldData.substr(headerEnd);

    // Remove trailing \r\n
    if (content.length() >= 2 && content.substr(content.length() - 2) == "\r\n") {
        content = content.substr(0, content.length() - 2);
    } else if (content.length() >= 1 && content.back() == '\n') {
        content = content.substr(0, content.length() - 1);
    }

    MultipartField field;
    field.content = content;

    // Parse headers
    std::istringstream headerStream(headers);
    std::string line;

    while (std::getline(headerStream, line)) {
        if (line.empty() || line == "\r") continue;

        // Remove \r if present
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }

        if (line.find("Content-Disposition:") == 0) {
            auto disposition = parseContentDisposition(line);
            field.name = disposition.first;
            field.filename = disposition.second;
        } else if (line.find("Content-Type:") == 0) {
            field.contentType = trim(line.substr(13)); // Skip "Content-Type: "
        }
    }

    if (!field.name.empty()) {
        fields_[field.name] = field.content;
        allFields_.push_back(field);
        LOG(INFO) << "Parsed field: " << field.name << " = " <<
                     (field.content.length() > 50 ? field.content.substr(0, 50) + "..." : field.content);
    }
}

std::string MultipartParser::trim(const std::string& str) {
    size_t start = str.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return "";

    size_t end = str.find_last_not_of(" \t\r\n");
    return str.substr(start, end - start + 1);
}

std::pair<std::string, std::string> MultipartParser::parseContentDisposition(const std::string& header) {
    std::string name, filename;

    // Parse name parameter
    std::regex nameRegex("name=\"([^\"]+)\"");
    std::smatch nameMatch;
    if (std::regex_search(header, nameMatch, nameRegex)) {
        name = nameMatch[1].str();
    }

    // Parse filename parameter (optional)
    std::regex filenameRegex("filename=\"([^\"]+)\"");
    std::smatch filenameMatch;
    if (std::regex_search(header, filenameMatch, filenameRegex)) {
        filename = filenameMatch[1].str();
    }

    return {name, filename};
}

} // namespace radio::cpp2