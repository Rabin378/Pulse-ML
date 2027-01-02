#include "imputer.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <sstream>
#include <stdexcept>
#include <charconv>
#include <locale>

namespace Cleaning {

std::vector<Row> impute(
    const Row& headers,
    std::vector<Row> rows,
    std::size_t column,
    Method method
) {

    // ========================================
    // 1. Validate the selected column
    // ========================================

    if (column >= headers.size()) {
        throw std::out_of_range(
            "Unknown column"
        );
    }

    // Return immediately if nothing is missing
    if (!detectMissing(headers, rows).byColumn[column]) {
        return rows;
    }

    // ========================================
    // 2. Collect existing observations
    // ========================================

    std::map<std::string, std::size_t> counts;

    std::vector<double> numbers;

    for (const auto& row : rows) {

        const auto& cell = row[column];

        // Skip missing observations
        if (isMissing(cell)) {
            continue;
        }

        // Count categorical values for mode
        if (method == Method::Mode) {
            ++counts[cell];
            continue;
        }

        // Convert text into a numeric value
        std::istringstream input(cell);

        input.imbue(std::locale::classic());

        double value;

        if (!(input >> value) ||
            !std::isfinite(value)) {

            throw std::invalid_argument(
                "Expected a finite number"
            );
        }

        input >> std::ws;

        if (!input.eof()) {
            throw std::invalid_argument(
                "Invalid numeric text"
            );
        }

        numbers.push_back(value);
    }

    std::string fill;

    // ========================================
    // 3. Mode imputation
    // ========================================

    if (method == Method::Mode) {

        if (counts.empty()) {
            throw std::invalid_argument(
                "No observed values"
            );
        }

        auto best = std::max_element(
            counts.begin(),
            counts.end(),

            [](const auto& a, const auto& b) {
                return a.second < b.second;
            }
        );

        fill = best->first;

    } else {

        if (numbers.empty()) {
            throw std::invalid_argument(
                "No observed values"
            );
        }

        double result;

        // ====================================
        // 4. Median imputation
        // ====================================

        if (method == Method::Median) {

            std::sort(
                numbers.begin(),
                numbers.end()
            );

            auto mid = numbers.size() / 2;

            result = numbers[mid];

            // Handle an even number of values
            if (numbers.size() % 2 == 0) {

                double left = numbers[mid - 1];

                if (left < 0 && result > 0) {
                    result = (left + result) / 2;
                } else {
                    result =
                        left + (result - left) / 2;
                }
            }

        } else {

            // ================================
            // 5. Mean imputation
            // ================================

            long double sum = 0;

            for (double x : numbers) {
                sum += x;
            }

            result = sum / numbers.size();
        }

        // Validate numerical result
        if (!std::isfinite(result)) {
            throw std::overflow_error(
                "Numeric overflow"
            );
        }

        // Convert numeric result into CSV text
        char buffer[64];

        auto converted = std::to_chars(
            buffer,
            buffer + sizeof(buffer),
            result
        );

        if (converted.ec != std::errc{}) {
            throw std::runtime_error(
                "Conversion failed"
            );
        }

        fill.assign(buffer, converted.ptr);
    }

    // ========================================
    // 6. Replace missing observations
    // ========================================

    for (auto& row : rows) {

        if (isMissing(row[column])) {
            row[column] = fill;
        }
    }

    // Return the cleaned dataset
    return rows;
}

}