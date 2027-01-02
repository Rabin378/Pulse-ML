#include "quality.hpp"

namespace Cleaning {

QualityReport assessQuality(
    const Row& headers,
    const std::vector<Row>& rows
) {
    QualityReport report;

    // Detect missing values and validate table structure.
    report.missing = detectMissing(headers, rows);

    // Percentages are undefined for an empty dataset.
    if (rows.empty()) {
        return report;
    }

    // Count duplicate occurrences.
    report.duplicateRows =
        detectDuplicates(headers, rows).size();

    // Calculate total number of cells.
    const double cells =
        static_cast<double>(rows.size()) * headers.size();

    // Calculate percentage of populated cells.
    report.completenessPct =
        100.0 * (cells - report.missing.missingCells)
        / cells;

    // Calculate percentage of distinct rows.
    report.distinctRowsPct =
        100.0 * (rows.size() - report.duplicateRows)
        / rows.size();

    return report;
}

}