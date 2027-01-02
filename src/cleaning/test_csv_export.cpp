#include "csv_export.hpp"

#include <cassert>
#include <iostream>
#include <stdexcept>

int main() {
    using namespace Cleaning;

    // Test 1: Basic CSV export
    assert(
        exportCSV(
            {"day", "sales"},
            {{"1", "100"}}
        ) ==
        "\"day\",\"sales\"\r\n\"1\",\"100\"\r\n"
    );

    // Test 2: Header containing comma
    assert(
        exportCSV({"a,b"}, {}) ==
        "\"a,b\"\r\n"
    );

    // Helper function for individual cells
    auto check = [](
        const std::string& input,
        const std::string& expected
    ) {
        assert(
            exportCSV({"x"}, {{input}}) ==
            "\"x\"\r\n" + expected + "\r\n"
        );
    };

    // Test 3: Embedded comma
    check(
        "Busan, Korea",
        "\"Busan, Korea\""
    );

    // Test 4: Embedded quotation marks
    check(
        "say \"hi\"",
        "\"say \"\"hi\"\"\""
    );

    // Test 5: Multiline text
    check(
        "a\nb",
        "\"a\nb\""
    );

    // Test 6: CRLF inside a cell
    check(
        "a\r\nb",
        "\"a\r\nb\""
    );

    // Test 7: Empty cell
    check("", "\"\"");

    // Test 8: UTF-8 and whitespace
    check(
        " 부산 ",
        "\" 부산 \""
    );

    // Test 9: Leading zeros
    check(
        "001",
        "\"001\""
    );

    // Helper for invalid datasets
    auto rejected = [](
        const Row& h,
        const std::vector<Row>& rows
    ) {
        try {
            exportCSV(h, rows);
        }
        catch (const std::invalid_argument&) {
            return true;
        }

        return false;
    };

    // Test 10: Empty header
    assert(rejected({}, {}));

    // Test 11: Short row
    assert(
        rejected(
            {"a", "b"},
            {{"1"}}
        )
    );

    // Test 12: Long row
    assert(
        rejected(
            {"a"},
            {{"1", "2"}}
        )
    );

    std::cout
        << "All 12 CSV export checks passed!\n";

    return 0;
}