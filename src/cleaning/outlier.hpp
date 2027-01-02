#pragma once

#include <vector>
#include <cstddef>

namespace Cleaning {

struct Outlier {

    std::size_t row;
    double value;

};

struct OutlierReport {

    double lowerBound = 0.0;
    double upperBound = 0.0;

    std::size_t validCount = 0;
    std::size_t ignoredCount = 0;

    std::vector<Outlier> outliers;

};

class OutlierDetector {

public:

    static OutlierReport detectIQR(
        const std::vector<double>& data,
        double multiplier = 1.5
    );

    static OutlierReport detectZScore(
        const std::vector<double>& data,
        double threshold = 3.0
    );

};

}