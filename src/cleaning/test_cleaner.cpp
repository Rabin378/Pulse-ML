#include "cleaner.hpp"

#include <iostream>
#include <stdexcept>

using Cleaning::detectMissing;
using Cleaning::isMissing;
using Cleaning::Row;

int main() {
    int passed = 0;
    int failed = 0;
    auto check = [&](bool ok, const char* label) {
        std::cout << (ok ? "[PASS] " : "[FAIL] ") << label << '\n';
        if (ok) ++passed;
        else ++failed;
    };

    check(isMissing(""), "Empty cell");
    check(isMissing(" \t\r\n"), "Whitespace only");
    check(!isMissing(" 0 "), "Zero is present");
    check(!isMissing("부산"), "UTF-8 text is present");
    check(!isMissing("NA") && !isMissing("null") && !isMissing("NaN"),
          "Literal text is preserved");

    const Row headers{"day", "revenue", "constant"};
    const std::vector<Row> sales{
        {"1","10","5"}, {"2","20","5"}, {"3","30","5"}, {"4","40","5"},
        {"5","50","5"}, {"6","","5"}, {"7","invalid","5"}
    };
    const auto result = detectMissing(headers, sales);
    check(result.rows == 7, "Seven data rows");
    check(result.missingCells == 1, "Invalid revenue is distinct from missing revenue");
    check(result.affectedRows == 1, "One affected sales row");
    check(result.byColumn == std::vector<std::size_t>{0, 1, 0}, "Revenue column only");

    const auto mixed = detectMissing(headers, {{"", " ", "5"}, {"", "", ""}});
    check(mixed.missingCells == 5, "Multiple blanks per row");
    check(mixed.affectedRows == 2, "Each affected row counted once");
    check(mixed.byColumn == std::vector<std::size_t>{2, 2, 1}, "Per-column counts");
    check(detectMissing({"x", "x"}, {{"1", ""}}).byColumn ==
          std::vector<std::size_t>{0, 1}, "Repeated headers stay separate");
    const auto empty = detectMissing(headers, {});
    check(empty.rows == 0 && empty.byColumn.size() == 3, "Header-only table");

    auto rejects = [](const Row& names, const Row& row) {
        try {
            detectMissing(names, {row});
        } catch (const std::invalid_argument&) {
            return true;
        }
        return false;
    };
    check(rejects({}, {}), "Missing header rejected");
    check(rejects(headers, {"1", "2"}), "Short row rejected");
    check(rejects(headers, {"1", "2", "3", "4"}), "Long row rejected");

    std::cout << "Passed: " << passed << "  Failed: " << failed << '\n';
    return failed == 0 ? 0 : 1;
}
