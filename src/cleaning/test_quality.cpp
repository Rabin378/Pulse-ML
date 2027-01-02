#include "quality.hpp"

#include <cassert>
#include <iostream>
#include <stdexcept>

int main() {
    using namespace Cleaning;

    const Row headers{"day", "revenue"};

    const auto q = assessQuality(headers, {
        {"1", "100"},
        {"2", ""},
        {"1", "100"},
        {"3", " "}
    });

    // Check missing values.
    assert(q.missing.missingCells == 2);
    assert(q.missing.affectedRows == 2);
    assert(q.missing.byColumn.at(1) == 2);

    // Check duplicates.
    assert(q.duplicateRows == 1);

    // Check percentages.
    assert(q.completenessPct == 75.0);
    assert(q.distinctRowsPct == 75.0);

    // Check empty dataset.
    const auto empty = assessQuality(headers, {});

    assert(!empty.completenessPct &&
           !empty.distinctRowsPct);

    // Check repeated empty rows.
    const auto repeated = assessQuality(
        {"x"},
        {{""}, {""}, {""}, {""}}
    );

    assert(repeated.completenessPct == 0.0);
    assert(repeated.distinctRowsPct == 25.0);

    // Check malformed rows.
    try {
        assessQuality(headers, {{"1"}});
        return 1;
    } catch (const std::invalid_argument&) {
    }

    std::cout << "All 10 quality checks passed!\n";

    return 0;
}