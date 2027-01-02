#include "outlier.hpp"
#include "../analytics/statistics.hpp"

#include <cmath>
#include <stdexcept>

namespace Cleaning {

namespace {

// Shared outlier detection logic
OutlierReport findOutliers(
    const std::vector<double>& data,
    double lower,
    double upper
) {

    if (!std::isfinite(lower) ||
        !std::isfinite(upper)) {

        throw std::overflow_error(
            "Outlier boundaries exceed numeric range"
        );
    }

    OutlierReport report;

    report.lowerBound = lower;
    report.upperBound = upper;

    for (std::size_t i = 0; i < data.size(); ++i) {

        const double value = data[i];

        // Ignore missing and non-finite values
        if (!std::isfinite(value)) {

            ++report.ignoredCount;
            continue;
        }

        ++report.validCount;

        // Detect unusual values
        if (value < lower || value > upper) {

            report.outliers.push_back({
                i + 1,
                value
            });
        }
    }

    return report;
}

}

// ========================================
// 1. IQR Outlier Detection
// ========================================

OutlierReport OutlierDetector::detectIQR(
    const std::vector<double>& data,
    double multiplier
) {

    // Validate multiplier
    if (!std::isfinite(multiplier) ||
        multiplier <= 0.0) {

        throw std::invalid_argument(
            "IQR multiplier must be positive"
        );
    }

    // Reuse our statistics engine
    const auto stats =
        Analytics::Statistics::calculate(data);

    const double lower =
        stats.q1 - multiplier * stats.iqr;

    const double upper =
        stats.q3 + multiplier * stats.iqr;

    return findOutliers(
        data,
        lower,
        upper
    );
}

// ========================================
// 2. Z-Score Outlier Detection
// ========================================

OutlierReport OutlierDetector::detectZScore(
    const std::vector<double>& data,
    double threshold
) {

    // Validate threshold
    if (!std::isfinite(threshold) ||
        threshold <= 0.0) {

        throw std::invalid_argument(
            "Z-score threshold must be positive"
        );
    }

    // Reuse our statistics engine
    const auto stats =
        Analytics::Statistics::calculate(data);

    // Constant dataset
    if (stats.stddev == 0.0) {

        return findOutliers(
            data,
            stats.mean,
            stats.mean
        );
    }

    // Calculate statistical boundaries
    const double lower =
        stats.mean - threshold * stats.stddev;

    const double upper =
        stats.mean + threshold * stats.stddev;

    return findOutliers(
        data,
        lower,
        upper
    );
}

}