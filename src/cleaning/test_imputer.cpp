#include "imputer.hpp"

#include <cassert>
#include <iostream>
#include <stdexcept>

int main() {

    using namespace Cleaning;

    // Create test dataset

    Row headers{
        "sales",
        "city"
    };

    std::vector<Row> rows{
        {"10", "Busan"},
        {"20", "Seoul"},
        {"90", "Busan"},
        {"", " "}
    };

    // Test 1: Mean imputation

    assert(
        impute(
            headers,
            rows,
            0,
            Method::Mean
        )[3][0] == "40"
    );

    std::cout
        << "[PASS] Mean imputation\n";

    // Test 2: Median imputation

    assert(
        impute(
            headers,
            rows,
            0,
            Method::Median
        )[3][0] == "20"
    );

    std::cout
        << "[PASS] Median imputation\n";

    // Test 3: Mode imputation

    assert(
        impute(
            headers,
            rows,
            1,
            Method::Mode
        )[3][1] == "Busan"
    );

    std::cout
        << "[PASS] Mode imputation\n";

    // Test 4: Original dataset preservation

    assert(rows[3][0].empty());

    std::cout
        << "[PASS] Original dataset preserved\n";

    // Test 5: Even-sized median

    assert(
        impute(
            {"x"},
            {
                {"1"},
                {"2"},
                {""}
            },
            0,
            Method::Median
        )[2][0] == "1.5"
    );

    std::cout
        << "[PASS] Even-sized median\n";

    // Tests 6–8: Invalid input handling

    for (auto cell : {"", "12abc", "invalid"}) {

        try {

            impute(
                {"x"},
                {
                    {cell},
                    {""}
                },
                0,
                Method::Mean
            );

            std::cerr
                << "[FAIL] Invalid input accepted\n";

            return 1;

        } catch (const std::invalid_argument&) {

            std::cout
                << "[PASS] Invalid input rejected\n";
        }
    }

    std::cout
        << "\n[SUCCESS] All 8 imputation tests passed!\n";

    return 0;
}