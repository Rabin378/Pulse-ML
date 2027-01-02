#include "cleaner.hpp"

#include <stdexcept>

namespace Cleaning {

bool isMissing(std::string_view cell) noexcept {
    return cell.find_first_not_of(" \t\r\n") == std::string_view::npos;
}

MissingReport detectMissing(const Row& headers, const std::vector<Row>& rows) {
    if (headers.empty()) {
        throw std::invalid_argument("Expected at least one CSV column");
    }

    MissingReport report;
    report.byColumn.resize(headers.size());

    for (const Row& row : rows) {
        if (row.size() != headers.size()) {
            throw std::invalid_argument("Unexpected column count in data row " +
                                        std::to_string(report.rows + 1));
        }

        bool hasMissing = false;
        for (std::size_t column = 0; column < row.size(); ++column) {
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

} // namespace Cleaning
