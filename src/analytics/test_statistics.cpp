
#include "statistics.hpp"

#include <iostream>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>

using Analytics::Statistics;

int passed = 0;
int failed = 0;

void check(
    bool condition,
    const std::string& name
) {
    if (condition) {
        std::cout << "[PASS] " << name << '\n';
        passed++;
    } else {
        std::cout << "[FAIL] " << name << '\n';
        failed++;
    }
}

bool near(double actual, double expected) {
    return std::abs(actual - expected) < 1e-6;
}

int main() {
    std::cout << "\nPULSE-ML STATISTICS ENGINE\n";
    std::cout << "==========================\n\n";

    // Test 1: Basic dataset
    auto result = Statistics::calculate(
        {10, 20, 30, 40, 50}
    );

    check(result.count == 5, "Count");
    check(near(result.mean, 30), "Mean");
    check(near(result.median, 30), "Median");
    check(near(result.min, 10), "Minimum");
    check(near(result.max, 50), "Maximum");
    check(near(result.range, 40), "Range");

    check(near(result.variance, 200), "Variance");

    check(
        near(result.stddev, std::sqrt(200.0)),
        "Standard deviation"
    );

    check(near(result.q1, 20), "First quartile");
    check(near(result.q3, 40), "Third quartile");
    check(near(result.iqr, 20), "IQR");
    check(near(result.p95, 48), "95th percentile");
    check(near(result.skewness, 0), "Skewness");
    check(near(result.kurtosis, -1.3), "Excess kurtosis");

    // Test 2: Unsorted dataset
    auto unsorted = Statistics::calculate(
        {50, 10, 40, 20, 30}
    );

    check(
        near(unsorted.median, 30),
        "Unsorted dataset"
    );

    // Test 3: Missing and invalid values
    double nan =
        std::numeric_limits<double>::quiet_NaN();

    double inf =
        std::numeric_limits<double>::infinity();

    auto missing = Statistics::calculate(
        {10, nan, 20, inf, 30}
    );

    check(missing.missing == 1, "Missing values");
    check(missing.invalid == 1, "Invalid values");
    check(missing.count == 3, "Valid value count");
    check(near(missing.mean, 20), "Cleaned mean");

    // Test 4: Constant dataset
    auto constant = Statistics::calculate(
        {5, 5, 5, 5}
    );

    check(
        near(constant.variance, 0),
        "Constant dataset variance"
    );

    check(
        std::isnan(constant.skewness),
        "Undefined constant skewness"
    );

    check(
        std::isnan(constant.kurtosis),
        "Undefined constant kurtosis"
    );

    // Test 5: Single observation
    auto single = Statistics::calculate({42});

    check(near(single.mean, 42), "Single value mean");
    check(near(single.variance, 0), "Single value variance");

    // Test 6: Even number of observations
    auto even = Statistics::calculate(
        {10, 20, 30, 40}
    );

    check(near(even.median, 25), "Even-sized median");

    // Test 7: Empty dataset
    bool emptyRejected = false;

    try {
        Statistics::calculate({});
    } catch (const std::invalid_argument&) {
        emptyRejected = true;
    }

    check(emptyRejected, "Empty dataset rejection");

    // Test 8: Invalid percentile
    bool percentileRejected = false;

    try {
        Statistics::percentile({10, 20}, 110);
    } catch (const std::invalid_argument&) {
        percentileRejected = true;
    }

    check(
        percentileRejected,
        "Invalid percentile rejection"
    );

    // Test 9: Percentile boundaries
    check(
        near(Statistics::percentile({10, 20, 30}, 0), 10),
        "0th percentile"
    );

    check(
        near(Statistics::percentile({10, 20, 30}, 100), 30),
        "100th percentile"
    );

    // Test 10: Positive skew
    auto skewed = Statistics::calculate(
        {1, 1, 1, 2, 100}
    );

    check(
        skewed.skewness > 0,
        "Positive skew detection"
    );

    std::cout << "\n==========================\n";
    std::cout << "Passed: " << passed << '\n';
    std::cout << "Failed: " << failed << '\n';

    return failed == 0 ? 0 : 1;
}
