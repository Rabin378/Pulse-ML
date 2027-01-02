#include "cleaner.hpp"

#include <map>
#include <stdexcept>

namespace Cleaning {

// ========================================
// 1. Check missing values
// ========================================

bool isMissing(std::string_view cell) noexcept {
    return cell.find_first_not_of(" \t\r\n")
           == std::string_view::npos;
}

// ========================================
// 2. Missing value detection
// ========================================

MissingReport detectMissing(
    const Row& headers,
    const std::vector<Row>& rows
) {
    if (headers.empty()) {
        throw std::invalid_argument(
            "Expected at least one CSV column"
        );
    }

    MissingReport report;

    report.byColumn.resize(headers.size());

    for (const Row& row : rows) {

        // Validate column count
        if (row.size() != headers.size()) {
            throw std::invalid_argument(
                "Unexpected column count in data row " +
                std::to_string(report.rows + 1)
            );
        }

        bool hasMissing = false;

        for (
            std::size_t column = 0;
            column < row.size();
            ++column
        ) {
            if (isMissing(row[column])) {
                ++report.byColumn[column];
                ++report.missingCells;

                hasMissing = true;
            }
        }

        if (hasMissing) {
            ++report.affectedRows;
        }

        ++report.rows;
    }

    return report;
}

// ========================================
// 3. Duplicate row detection
// ========================================

std::vector<DuplicateMatch> detectDuplicates(
    const Row& headers,
    const std::vector<Row>& rows
) {
    if (headers.empty()) {
        throw std::invalid_argument(
            "Expected at least one CSV column"
        );
    }

    // Store each unique row and its first position
    std::map<Row, std::size_t> firstSeen;

    // Store detected duplicates
    std::vector<DuplicateMatch> matches;

    for (std::size_t i = 0; i < rows.size(); ++i) {

        const Row& row = rows[i];

        // Validate column count
        if (row.size() != headers.size()) {
            throw std::invalid_argument(
                "Unexpected column count in data row " +
                std::to_string(i + 1)
            );
        }

        // Attempt to insert the current row
        const auto [original, inserted] =
            firstSeen.try_emplace(row, i + 1);

        // Existing row means duplicate
        if (!inserted) {
            matches.push_back({
                i + 1,
                original->second
            });
        }
    }

    return matches;
}

} // namespace Cleaning