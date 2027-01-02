#include "csv_export.hpp"
#include <stdexcept>

namespace Cleaning {

std::string exportCSV(
    const Row& headers,
    const std::vector<Row>& rows
) {
    if (headers.empty()) {
        throw std::invalid_argument(
            "Missing CSV header"
        );
    }

    std::string csv;

    auto append = [&](const Row& row) {

        // Validate row structure
        if (row.size() != headers.size()) {
            throw std::invalid_argument(
                "CSV row width mismatch"
            );
        }

        bool first = true;

        for (const auto& cell : row) {

            // Separate columns
            if (!first) {
                csv += ',';
            }

            first = false;

            // Opening quotation mark
            csv += '"';

            for (char c : cell) {

                // Escape embedded quotation marks
                if (c == '"') {
                    csv += '"';
                }

                csv += c;
            }

            // Closing quotation mark
            csv += '"';
        }

        // CSV record separator
        csv += "\r\n";
    };

    // Write column headers
    append(headers);

    // Write dataset rows
    for (const auto& row : rows) {
        append(row);
    }

    return csv;
}

}