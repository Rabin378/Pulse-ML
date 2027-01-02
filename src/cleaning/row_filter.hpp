#pragma once

#include "cleaner.hpp"

namespace Cleaning {

struct FilterResult {

    // Complete rows
    std::vector<Row> kept;

    // Original row numbers removed
    std::vector<std::size_t> removedRows;
};

// Remove rows containing missing cells
FilterResult dropIncomplete(
    const Row& headers,
    const std::vector<Row>& rows
);

}