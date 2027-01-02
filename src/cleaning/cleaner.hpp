#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace Cleaning {

using Row = std::vector<std::string>;

// Missing value analysis report
struct MissingReport {
    std::size_t rows = 0;
    std::size_t affectedRows = 0;
    std::size_t missingCells = 0;

    std::vector<std::size_t> byColumn;
};

// Check whether a cell is missing
bool isMissing(std::string_view cell) noexcept;

// Detect missing values
MissingReport detectMissing(
    const Row& headers,
    const std::vector<Row>& rows
);

// Duplicate row information
struct DuplicateMatch {
    std::size_t row;
    std::size_t firstRow;
};

// Detect duplicate rows
std::vector<DuplicateMatch> detectDuplicates(
    const Row& headers,
    const std::vector<Row>& rows
);

} // namespace Cleaning