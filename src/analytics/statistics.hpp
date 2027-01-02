
#ifndef PULSEML_STATISTICS_HPP
#define PULSEML_STATISTICS_HPP

#include <vector>
#include <cstddef>

namespace Analytics {

struct StatisticsResult {
    std::size_t count = 0;
    std::size_t missing = 0;
    std::size_t invalid = 0;

    double mean = 0.0;
    double median = 0.0;
    double min = 0.0;
    double max = 0.0;
    double range = 0.0;

    double variance = 0.0;
    double stddev = 0.0;

    double q1 = 0.0;
    double q3 = 0.0;
    double iqr = 0.0;
    double p95 = 0.0;

    double skewness = 0.0;
    double kurtosis = 0.0;
};

class Statistics {
public:
    static StatisticsResult calculate(
        const std::vector<double>& data
    );

    static double percentile(
        const std::vector<double>& data,
        double p
    );
};

}

#endif
