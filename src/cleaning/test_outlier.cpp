#include "outlier.hpp"

#include <iostream>
#include <cmath>
#include <limits>
#include <stdexcept>

using Cleaning::OutlierDetector;

int main() {

    int passed = 0;
    int failed = 0;

    auto check = [&](bool condition,
                     const char* message) {

        if (condition) {

            std::cout << "[PASS] "
                      << message << '\n';

            ++passed;

        } else {

            std::cout << "[FAIL] "
                      << message << '\n';

            ++failed;
        }
    };

    // ========================================
    // Test 1: IQR detection
    // ========================================

    const std::vector<double> data{
        10, 12, 14, 16, 18, 20, 100
    };

    const auto iqr =
        OutlierDetector::detectIQR(data);

    check(
        iqr.outliers.size() == 1,
        "IQR detects one outlier"
    );

    check(
        iqr.outliers.size() == 1 &&
        iqr.outliers[0].value == 100,
        "Correct outlier value"
    );

    check(
        iqr.outliers.size() == 1 &&
        iqr.outliers[0].row == 7,
        "Original row number preserved"
    );

    check(
        iqr.lowerBound == 4,
        "Correct lower IQR boundary"
    );

    check(
        iqr.upperBound == 28,
        "Correct upper IQR boundary"
    );

    // ========================================
    // Test 2: Normal dataset
    // ========================================

    const auto normal =
        OutlierDetector::detectIQR(
            {10, 11, 12, 13, 14}
        );

    check(
        normal.outliers.empty(),
        "Normal dataset accepted"
    );

    // ========================================
    // Test 3: Z-score detection
    // ========================================

    const auto zscore =
        OutlierDetector::detectZScore(
            {
                10, 10, 10, 10, 10,
                10, 10, 10, 10, 10,
                10, 1000
            }
        );

    check(
        zscore.outliers.size() == 1,
        "Z-score detects extreme value"
    );

    check(
        zscore.outliers.size() == 1 &&
        zscore.outliers[0].value == 1000,
        "Correct Z-score outlier"
    );

    // ========================================
    // Test 4: Constant dataset
    // ========================================

    const auto constant =
        OutlierDetector::detectZScore(
            {5, 5, 5, 5}
        );

    check(
        constant.outliers.empty(),
        "Constant dataset handled"
    );

    // ========================================
    // Test 5: Missing values
    // ========================================

    const double nan =
        std::numeric_limits<double>::quiet_NaN();

    const double inf =
        std::numeric_limits<double>::infinity();

    const auto missing =
        OutlierDetector::detectIQR(
            {
                10, 12, nan, 14, 16,
                18, 20, inf, 100
            }
        );

    check(
        missing.ignoredCount == 2,
        "Missing and infinite values ignored"
    );

    check(
        missing.validCount == 7,
        "Valid observations counted"
    );

    check(
        missing.outliers.size() == 1 &&
        missing.outliers[0].row == 9,
        "Row position preserved after missing values"
    );

    // ========================================
    // Test 6: Invalid multiplier
    // ========================================

    bool multiplierRejected = false;

    try {

        OutlierDetector::detectIQR(
            data, -1.0
        );

    } catch (const std::invalid_argument&) {

        multiplierRejected = true;
    }

    check(
        multiplierRejected,
        "Invalid IQR multiplier rejected"
    );

    // ========================================
    // Test 7: Invalid threshold
    // ========================================

    bool thresholdRejected = false;

    try {

        OutlierDetector::detectZScore(
            data, 0.0
        );

    } catch (const std::invalid_argument&) {

        thresholdRejected = true;
    }

    check(
        thresholdRejected,
        "Invalid Z-score threshold rejected"
    );

    // ========================================
    // Test 8: Empty dataset
    // ========================================

    bool emptyRejected = false;

    try {

        OutlierDetector::detectIQR({});

    } catch (const std::invalid_argument&) {

        emptyRejected = true;
    }

    check(
        emptyRejected,
        "Empty dataset rejected"
    );

    // ========================================
    // Test 9: Negative outlier
    // ========================================

    const auto negative =
        OutlierDetector::detectIQR(
            {-100, 10, 12, 14, 16, 18, 20}
        );

    check(
        negative.outliers.size() == 1 &&
        negative.outliers[0].value == -100,
        "Negative outlier detected"
    );

    // Final summary

    std::cout << "\n========================\n";

    std::cout << "Passed: "
              << passed << '\n';

    std::cout << "Failed: "
              << failed << '\n';

    return failed == 0 ? 0 : 1;
}