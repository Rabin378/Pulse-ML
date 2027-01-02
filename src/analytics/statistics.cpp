
#include "statistics.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace Analytics {

namespace {

// Calculate a percentile from sorted, finite values.
double sortedPercentile(
    const std::vector<double>& sorted,
    double p
) {
    if (sorted.empty()) {
        throw std::invalid_argument("Empty dataset");
    }

    if (!std::isfinite(p) || p < 0.0 || p > 100.0) {
        throw std::invalid_argument(
            "Percentile must be between 0 and 100"
        );
    }

    const long double position =
        (p / 100.0L) * (sorted.size() - 1);

    const std::size_t lower =
        static_cast<std::size_t>(std::floor(position));

    const std::size_t upper =
        static_cast<std::size_t>(std::ceil(position));

    const long double weight = position - lower;

    return static_cast<double>(
        (1.0L - weight) * sorted[lower] +
        weight * sorted[upper]
    );
}

double checkedDouble(long double value) {
    if (!std::isfinite(value) ||
        std::abs(value) >
        std::numeric_limits<double>::max()) {
        throw std::overflow_error(
            "Statistical result exceeds double precision range"
        );
    }

    return static_cast<double>(value);
}

}

// Public percentile function
double Statistics::percentile(
    const std::vector<double>& data,
    double p
) {
    std::vector<double> clean;

    for (double value : data) {
        if (std::isfinite(value)) {
            clean.push_back(value);
        }
    }

    std::sort(clean.begin(), clean.end());

    return sortedPercentile(clean, p);
}

// Main statistics engine
StatisticsResult Statistics::calculate(
    const std::vector<double>& data
) {
    StatisticsResult result;
    std::vector<double> clean;

    clean.reserve(data.size());

    // 1. Remove missing and non-finite values
    for (double value : data) {
        if (std::isnan(value)) {
            result.missing++;
        } else if (!std::isfinite(value)) {
            result.invalid++;
        } else {
            clean.push_back(value);
        }
    }

    if (clean.empty()) {
        throw std::invalid_argument(
            "Dataset contains no valid numeric values"
        );
    }

    result.count = clean.size();

    // 2. Sort values
    std::sort(clean.begin(), clean.end());

    result.min = clean.front();
    result.max = clean.back();

    result.range = checkedDouble(
        static_cast<long double>(result.max) - result.min
    );

    // 3. Mean and population variance
    // Welford's online algorithm
    long double mean = 0.0L;
    long double m2 = 0.0L;

    std::size_t n = 0;

    for (double value : clean) {
        ++n;

        const long double delta = value - mean;
        mean += delta / n;

        const long double delta2 = value - mean;
        m2 += delta * delta2;
    }

    const long double variance =
        std::max(0.0L, m2 / n);

    const long double stddev = std::sqrt(variance);

    result.mean = checkedDouble(mean);
    result.variance = checkedDouble(variance);
    result.stddev = checkedDouble(stddev);

    // 4. Median, quartiles and percentile
    result.median = sortedPercentile(clean, 50.0);
    result.q1 = sortedPercentile(clean, 25.0);
    result.q3 = sortedPercentile(clean, 75.0);
    result.p95 = sortedPercentile(clean, 95.0);

    result.iqr = checkedDouble(
        static_cast<long double>(result.q3) - result.q1
    );

    // 5. Skewness and excess kurtosis
    if (stddev > 0.0L) {
        long double thirdMoment = 0.0L;
        long double fourthMoment = 0.0L;

        for (double value : clean) {
            const long double z =
                (value - mean) / stddev;

            const long double z2 = z * z;

            thirdMoment += z2 * z;
            fourthMoment += z2 * z2;
        }

        result.skewness = checkedDouble(
            thirdMoment / n
        );

        result.kurtosis = checkedDouble(
            fourthMoment / n - 3.0L
        );

    } else {
        // Undefined for a constant dataset
        result.skewness =
            std::numeric_limits<double>::quiet_NaN();

        result.kurtosis =
            std::numeric_limits<double>::quiet_NaN();
    }

    return result;
}

}

