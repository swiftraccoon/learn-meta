#pragma once

#include <string>
#include <map>
#include <vector>

namespace radio::cpp2 {

struct MultipartField {
    std::string name;
    std::string filename;
    std::string contentType;
    std::string content;
};

class MultipartParser {
public:
    explicit MultipartParser(const std::string& contentType);

    bool parse(const std::string& body);
    std::map<std::string, std::string> getFields() const;
    std::vector<MultipartField> getAllFields() const;
    bool hasField(const std::string& name) const;
    std::string getField(const std::string& name) const;

private:
    std::string boundary_;
    std::map<std::string, std::string> fields_;
    std::vector<MultipartField> allFields_;

    bool extractBoundary(const std::string& contentType);
    void parseField(const std::string& fieldData);
    std::string trim(const std::string& str);
    std::pair<std::string, std::string> parseContentDisposition(const std::string& header);
};

} // namespace radio::cpp2