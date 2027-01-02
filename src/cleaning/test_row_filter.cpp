#include "row_filter.hpp"

#include <iostream>
#include <stdexcept>

int main() {

    using namespace Cleaning;

    // Create test headers
    const Row headers{
        "day",
        "revenue"
    };

    // Create test dataset
    std::vector<Row> rows{
        {"1", "0"},
        {"2", ""},
        {"3", "invalid"},
        {"4", " \t"},
        {"", ""},
        {"1", "0"}
    };

    // Preserve original dataset
    const auto original = rows;

    // Execute filtering
    const auto result =
        dropIncomplete(headers, rows);

    // Expected remaining rows
    const std::vector<Row> expected{
        {"1", "0"},
        {"3", "invalid"},
        {"1", "0"}
    };

    // Expected removed row numbers
    const std::vector<std::size_t> removed{
        2, 4, 5
    };

    // Test filtering and original data preservation
    if (result.kept != expected ||
        result.removedRows != removed ||
        rows != original) {

        std::cerr << "Row filtering failed\n";

        return 1;
    }

    // Test empty dataset
    if (!dropIncomplete(headers, {}).kept.empty()) {
        return 1;
    }

    // Test completely missing dataset
    if (!dropIncomplete(
        headers, {{"", ""}}
    ).kept.empty()) {
        return 1;
    }

    // Test inconsistent column count
    try {

        dropIncomplete(
            headers,
            {{"1"}}
        );

        return 1;

    } catch (const std::invalid_argument&) {

        std::cout << "Short row rejected\n";
    }

    std::cout
        << "PASS: kept 3 rows, removed rows 2, 4 and 5\n";

    return 0;
}