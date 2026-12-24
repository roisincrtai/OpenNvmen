#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace numen::asset {

std::string encodeBase64(const std::vector<std::uint8_t> &bytes);
std::optional<std::vector<std::uint8_t>> decodeBase64(std::string_view text);

struct DataUri {
    std::string mimeType;
    std::vector<std::uint8_t> bytes;
};

bool isDataUri(std::string_view uri);
std::optional<DataUri> decodeDataUri(std::string_view uri);
std::string decodePercent(std::string_view uri);

}
