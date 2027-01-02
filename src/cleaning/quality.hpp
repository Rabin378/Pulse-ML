#pragma once

#include "cleaner.hpp"
#include <optional>

namespace Cleaning {

struct QualityReport {
    MissingReport missing;

    std::size_t duplicateRows = 0;

    std::optional<double> completenessPct;
    std::optional<double> distinctRowsPct;
};

QualityReport assessQuality(
    const Row& headers,
    const std::vector<Row>& rows
);

}