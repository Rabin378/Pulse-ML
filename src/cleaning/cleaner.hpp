#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace Cleaning {

using Row = std::vector<std::string>;

struct MissingReport {
    std::size_t rows = 0;
    std::size_t affectedRows = 0;
    std::size_t missingCells = 0;
    // Indexes follow the original CSV header order, including duplicate names.
    std::vector<std::size_t> byColumn;
};

bool isMissing(std::string_view cell) noexcept;

// Pass parsed data rows only. The header determines the expected row width.
MissingReport detectMissing(const Row& headers, const std::vector<Row>& rows);

} // namespace Cleaning
