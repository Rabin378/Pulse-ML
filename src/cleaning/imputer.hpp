#pragma once

#include "cleaner.hpp"

namespace Cleaning {

// Available imputation methods
enum class Method {
    Mean,
    Median,
    Mode
};

// Return a cleaned copy of the dataset
std::vector<Row> impute(
    const Row& headers,
    std::vector<Row> rows,
    std::size_t column,
    Method method
);

}