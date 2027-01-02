#include "row_filter.hpp"

#include <algorithm>
#include <stdexcept>

namespace Cleaning {

FilterResult dropIncomplete(
    const Row& headers,
    const std::vector<Row>& rows
) {

    // 1. Validate headers
    if (headers.empty()) {
        throw std::invalid_argument(
            "Expected at least one CSV column"
        );
    }

    FilterResult result;

    // 2. Iterate through every row
    for (std::size_t i = 0; i < rows.size(); ++i) {

        const Row& row = rows[i];

        // 3. Validate column count
        if (row.size() != headers.size()) {
            throw std::invalid_argument(
                "Unexpected column count in data row " +
                std::to_string(i + 1)
            );
        }

        // 4. Check for missing cells
        if (std::any_of(
            row.begin(),
            row.end(),
            isMissing
        )) {

            // Record incomplete row
            result.removedRows.push_back(i + 1);

        } else {

            // Preserve complete row
            result.kept.push_back(row);
        }
    }

    // 5. Return filtering result
    return result;
}

}