#pragma once

#include "cleaner.hpp"
#include <regex>
#include <stdexcept>

namespace Cleaning {

inline void checkExportRow(const Row& row) {

    // Allow ordinary signed numeric values
    static const std::regex number(
        R"([+-]([0-9]+(\.[0-9]*)?|\.[0-9]+)([eE][+-]?[0-9]+)?)"
    );

    for (const auto& cell : row) {

        auto i = cell.find_first_not_of(' ');

        if (i == std::string::npos) {
            continue;
        }

        const auto s = cell.substr(i);

        // Preserve legitimate signed numbers
        if ((s[0] == '-' || s[0] == '+') &&
            s.size() <= 128 &&
            std::regex_match(s, number)) {

            continue;
        }

        // Reject spreadsheet-sensitive prefixes
        if (
            s.find_first_of("=+-@\t\r\n") == 0 ||
            s.rfind("＝", 0) == 0 ||
            s.rfind("＋", 0) == 0 ||
            s.rfind("－", 0) == 0 ||
            s.rfind("＠", 0) == 0
        ) {
            throw std::invalid_argument(
                "Spreadsheet-sensitive cell or header"
            );
        }
    }
}

}