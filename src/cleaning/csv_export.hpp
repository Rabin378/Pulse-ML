#pragma once

#include "cleaner.hpp"

namespace Cleaning {

std::string exportCSV(
    const Row& headers,
    const std::vector<Row>& rows
);

}