#ifdef _WIN32
#define _WIN32_WINNT 0x0A00
#endif

#include "httplib.h"
#include "auth/database.hpp"
#include "auth/security.hpp"
#include "auth/user.hpp"
#include "auth/session.hpp"
#include "analytics/statistics.hpp"
#include "cleaning/quality.hpp"
#include "cleaning/imputer.hpp"
#include "cleaning/row_filter.hpp"
#include "cleaning/csv_export.hpp"
#include "cleaning/outlier.hpp"
#include "cleaning/export_guard.hpp"
#include <limits>
#include <locale>
#include <utility>
#include <fstream>
#include <filesystem>
#include <algorithm>
#include <stdexcept>
#include <cstdlib>
#include <cstdint>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <random>
#include <sstream>
#include <string>
#include <vector>
#include <chrono>
#include <mutex>
#include <unordered_map>

// Apply strict HTTP security headers to every response
void set_security_headers(httplib::Response& res) {
    res.set_header("X-Content-Type-Options", "nosniff");
    res.set_header("X-Frame-Options", "DENY");
    res.set_header("Referrer-Policy", "strict-origin-when-cross-origin");
    res.set_header("Permissions-Policy", "geolocation=(), microphone=(), camera=()");
}

struct ColumnStats {
    std::string name;
    Analytics::StatisticsResult result;
    std::vector<double> values;
    std::vector<std::size_t> sampleRows;

};

// JSON does not support NaN or infinity.
void write_number(std::ostream& out, double value) {
    if (std::isfinite(value)) out << value;
    else out << "null";
}

// Escape strings safely for JSON
std::string escape_json(const std::string& s) {
    std::ostringstream o;
    for (unsigned char c : s) {
        if (c == '"') o << "\\\"";
        else if (c == '\\') o << "\\\\";
        else if (c < 0x20) o << "\\u00" << std::hex << std::setw(2)
                             << std::setfill('0') << static_cast<int>(c);
        else o << static_cast<char>(c);
    }
    return o.str();
}

// Validate UTF-8 and reject binary/control bytes (except CSV whitespace).
bool valid_csv_text(const std::string& s) {
    for (size_t i = 0; i < s.size();) {
        unsigned char c = s[i++];
        if (c < 128) {
            if ((c < 32 && c != '\n' && c != '\r' && c != '\t') || c == 127) return false;
            continue;
        }
        unsigned int cp; size_t n; unsigned int minimum;
        if (c >= 0xC2 && c <= 0xDF) { cp = c & 31; n = 1; minimum = 0x80; }
        else if (c >= 0xE0 && c <= 0xEF) { cp = c & 15; n = 2; minimum = 0x800; }
        else if (c >= 0xF0 && c <= 0xF4) { cp = c & 7; n = 3; minimum = 0x10000; }
        else return false;
        if (n > s.size() - i) return false;
        while (n--) {
            unsigned char d = s[i++];
            if ((d & 0xC0) != 0x80) return false;
            cp = (cp << 6) | (d & 63);
        }
        if (cp < minimum || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return false;
    }
    return true;
}

// Read one CSV record, including quoted commas, escaped quotes and newlines.
bool read_csv_record(const std::string& s, size_t& i, std::vector<std::string>& row) {
    row.clear();
    std::string cell;
    bool quoted = false, closed = false;
    while (i < s.size()) {
        char c = s[i++];
        if (quoted) {
            if (c == '"') {
                if (i < s.size() && s[i] == '"') { cell += '"'; ++i; }
                else { quoted = false; closed = true; }
            } else cell += c;
        } else if (c == ',' || c == '\n' || c == '\r') {
            row.push_back(cell); cell.clear(); closed = false;
            if (c != ',') {
                if (c == '\r' && i < s.size() && s[i] == '\n') ++i;
                return true;
            }
        } else if (c == '"' && cell.empty() && !closed) quoted = true;
        else if (c == '"' || closed) return false;
        else cell += c;
    }
    if (quoted) return false;
    row.push_back(cell);
    return true;
}

std::string trim_cell(const std::string& s) {
    auto first = s.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return "";
    return s.substr(first, s.find_last_not_of(" \t\r\n") - first + 1);
}

// Built-in Synthetic E-Commerce Dataset Generator (Solves having no SQL data)


// ============================================
// DATA CLEANING - REUSABLE CSV TABLE PARSER
// ============================================

struct CleaningTable {
    Cleaning::Row headers;
    std::vector<Cleaning::Row> rows;
};

CleaningTable parse_cleaning_csv(
    const std::string& csv_text,
    bool allow_empty = false
) {
    CleaningTable table;

    // Reject binary and invalid UTF-8 files
    if (csv_text.compare(0, 8, "bplist00") == 0 ||
        !valid_csv_text(csv_text)) {

        throw std::invalid_argument(
            "Upload a valid UTF-8 CSV file"
        );
    }

    // Skip UTF-8 byte order mark
    std::size_t pos =
        csv_text.compare(0, 3, "\xEF\xBB\xBF") == 0
        ? 3 : 0;

    // Read headers
    if (pos == csv_text.size() ||
        !read_csv_record(
            csv_text,
            pos,
            table.headers
        )) {

        throw std::invalid_argument(
            "Empty CSV or invalid header"
        );
    }

    // Validate column names
    for (auto& header : table.headers) {
        header = trim_cell(header);

        if (header.empty()) {
            throw std::invalid_argument(
                "Empty column name"
            );
        }
    }

    // Limit the size of the expanded table
    constexpr std::size_t MAX_COLUMNS = 1000;
    constexpr std::size_t MAX_ROWS = 100000;
    constexpr std::size_t MAX_CELLS = 1000000;

    if (table.headers.size() > MAX_COLUMNS) {
        throw std::invalid_argument(
            "Too many columns"
        );
    }

    // Read original data rows
    while (pos < csv_text.size()) {

        Cleaning::Row row;

        if (!read_csv_record(csv_text, pos, row)) {
            throw std::invalid_argument(
                "Invalid CSV quoting"
            );
        }

        // Match the existing analysis parser
        if (row.size() == 1 &&
            trim_cell(row[0]).empty() &&
            table.headers.size() != 1) {

            continue;
        }

        if (row.size() != table.headers.size()) {
            throw std::invalid_argument(
                "Inconsistent CSV column count"
            );
        }

        if (table.rows.size() >= MAX_ROWS ||
            table.rows.size() >=
                MAX_CELLS / table.headers.size()) {

            throw std::invalid_argument(
                "Dataset exceeds cleaning limits"
            );
        }

        table.rows.push_back(std::move(row));
    }

   if (table.rows.empty() && !allow_empty) {
    throw std::invalid_argument(
        "CSV contains no data rows"
    );
}

    return table;
}
// ============================================
// DATA QUALITY JSON SERIALIZER
// ============================================

std::string quality_to_json(
    const CleaningTable& table
) {
    const auto report = Cleaning::assessQuality(
        table.headers,
        table.rows
    );

    std::ostringstream json;

    json.imbue(std::locale::classic());
    json << std::setprecision(15);

    json << "{";

    json << "\"total_rows\":"
         << table.rows.size();

    json << ",\"total_columns\":"
         << table.headers.size();

    json << ",\"total_cells\":"
         << table.rows.size() * table.headers.size();

    json << ",\"missing_cells\":"
         << report.missing.missingCells;

    json << ",\"affected_rows\":"
         << report.missing.affectedRows;

    json << ",\"duplicate_rows\":"
         << report.duplicateRows;

    json << ",\"distinct_rows\":"
         << table.rows.size() - report.duplicateRows;

    // Completeness percentage
    json << ",\"completeness_pct\":";

    if (report.completenessPct.has_value()) {
        write_number(
            json,
            *report.completenessPct
        );
    } else {
        json << "null";
    }

    // Distinct rows percentage
    json << ",\"distinct_rows_pct\":";

    if (report.distinctRowsPct.has_value()) {
        write_number(
            json,
            *report.distinctRowsPct
        );
    } else {
        json << "null";
    }

    // Per-column missing value diagnostics
    json << ",\"columns\":[";

    for (std::size_t i = 0;
         i < table.headers.size();
         ++i) {

        if (i > 0) {
            json << ",";
        }

        const auto missing =
            report.missing.byColumn.at(i);

        const double missing_pct =
          table.rows.empty()
        ? std::numeric_limits<double>::quiet_NaN()
        : 100.0 * missing / table.rows.size();

        json << "{";

        json << "\"index\":" << i;

        json << ",\"name\":\""
             << escape_json(table.headers[i])
             << "\"";

        json << ",\"missing\":"
             << missing;

        json << ",\"missing_pct\":";

        write_number(json, missing_pct);

        json << "}";
    }

    json << "]";

    json << "}";

    return json.str();
}
// ============================================
// DATA CLEANING ENGINE INTEGRATION
// ============================================

std::string clean_table_to_json(
    CleaningTable table,
    const std::string& action,
    const std::string& column_text
) {
    const std::size_t original_rows =
        table.rows.size();

    std::size_t filled_cells = 0;

    // ----------------------------------------
    // OPERATION 1: DROP MISSING ROWS
    // ----------------------------------------

    if (action == "drop_missing") {

        auto result = Cleaning::dropIncomplete(
            table.headers,
            table.rows
        );

        table.rows = std::move(result.kept);
    }

    // ----------------------------------------
    // OPERATION 2: DROP DUPLICATE ROWS
    // ----------------------------------------

    else if (action == "drop_duplicates") {

        const auto duplicates =
            Cleaning::detectDuplicates(
                table.headers,
                table.rows
            );

        std::vector<bool> remove(
            table.rows.size(),
            false
        );

        // Duplicate row numbers are one-based
        for (const auto& duplicate : duplicates) {

            if (duplicate.row == 0 ||
                duplicate.row > table.rows.size()) {

                throw std::logic_error(
                    "Invalid duplicate row index"
                );
            }

            remove[duplicate.row - 1] = true;
        }

        std::vector<Cleaning::Row> unique_rows;

        unique_rows.reserve(table.rows.size());

        for (std::size_t i = 0;
             i < table.rows.size();
             ++i) {

            if (!remove[i]) {
                unique_rows.push_back(
                    std::move(table.rows[i])
                );
            }
        }

        table.rows = std::move(unique_rows);
    }

    // ----------------------------------------
    // OPERATION 3: IMPUTATION
    // ----------------------------------------

    else if (
        action == "mean" ||
        action == "median" ||
        action == "mode"
    ) {
        if (column_text.empty()) {

            throw std::invalid_argument(
                "Column index is required"
            );
        }

        // Validate the column index
        if (column_text.find_first_not_of(
                "0123456789"
            ) != std::string::npos) {

            throw std::invalid_argument(
                "Invalid column index"
            );
        }

        std::size_t column = 0;

        try {
            const auto parsed =
                std::stoull(column_text);

            if (parsed >= table.headers.size()) {
                throw std::invalid_argument(
                    "Column index out of range"
                );
            }

            column = static_cast<std::size_t>(
                parsed
            );
        }
        catch (const std::out_of_range&) {

            throw std::invalid_argument(
                "Column index out of range"
            );
        }

        Cleaning::Method method =
            Cleaning::Method::Mean;

        if (action == "median") {
            method = Cleaning::Method::Median;
        }
        else if (action == "mode") {
            method = Cleaning::Method::Mode;
        }

        // Count cells that need replacement
        std::size_t largest_cell = 0;

        for (const auto& row : table.rows) {

            if (Cleaning::isMissing(row[column])) {
                ++filled_cells;
            }

            largest_cell = std::max(
                largest_cell,
                row[column].size()
            );
        }

        // Prevent excessive expansion during
        // text-based mode imputation
        constexpr std::size_t MAX_FILL_BYTES =
            10 * 1024 * 1024;

        if (action == "mode" &&
            filled_cells > 0 &&
            largest_cell >
                MAX_FILL_BYTES / filled_cells) {

            throw std::invalid_argument(
                "Imputation exceeds output limit"
            );
        }

        table.rows = Cleaning::impute(
            table.headers,
            std::move(table.rows),
            column,
            method
        );
    }

    // ----------------------------------------
    // INVALID OPERATION
    // ----------------------------------------

    else {

        throw std::invalid_argument(
            "Unsupported cleaning operation"
        );
    }

    // Generate cleaned CSV
    const std::string cleaned_csv =
        Cleaning::exportCSV(
            table.headers,
            table.rows
        );

    // Recalculate data quality
    const std::string quality =
        quality_to_json(table);

    // Generate JSON response
    std::ostringstream json;

    json << "{";

    json << "\"success\":true";

    json << ",\"action\":\""
         << escape_json(action)
         << "\"";

    json << ",\"original_rows\":"
         << original_rows;

    json << ",\"remaining_rows\":"
         << table.rows.size();

    json << ",\"removed_rows\":"
         << original_rows - table.rows.size();

    json << ",\"filled_cells\":"
         << filled_cells;

    json << ",\"quality\":"
         << quality;

    json << ",\"cleaned_csv\":\""
         << escape_json(cleaned_csv)
         << "\"";

    json << "}";

    return json.str();
}
// ============================================
// OUTLIER DETECTION ENGINE INTEGRATION
// ============================================

std::string outliers_to_json(
    const CleaningTable& table,
    const std::string& method,
    const std::string& column_text
) {
    // Validate detection method
    if (method != "iqr" && method != "zscore") {
        throw std::invalid_argument(
            "Supported methods are iqr and zscore"
        );
    }

    // Validate column selection
    if (column_text.empty()) {
        throw std::invalid_argument(
            "Column index is required"
        );
    }

    if (column_text.find_first_not_of(
            "0123456789"
        ) != std::string::npos) {

        throw std::invalid_argument(
            "Invalid column index"
        );
    }

    std::size_t column = 0;

    try {
        const auto parsed =
            std::stoull(column_text);

        if (parsed >= table.headers.size()) {
            throw std::invalid_argument(
                "Column index out of range"
            );
        }

        column = static_cast<std::size_t>(parsed);
    }
    catch (const std::out_of_range&) {
        throw std::invalid_argument(
            "Column index out of range"
        );
    }

    // Preserve the original data row positions
    std::vector<double> values;

    values.reserve(table.rows.size());

    std::size_t missing_count = 0;
    std::size_t invalid_count = 0;

    const double unavailable =
        std::numeric_limits<double>::quiet_NaN();

    for (const auto& row : table.rows) {

        const std::string cell =
            trim_cell(row[column]);

        // Handle missing values
        if (cell.empty()) {

            ++missing_count;
            values.push_back(unavailable);
            continue;
        }

        // Parse numeric values
        try {
            std::size_t used = 0;

            const double value =
                std::stod(cell, &used);

            if (used == cell.size() &&
                std::isfinite(value)) {

                values.push_back(value);
                continue;
            }
        }
        catch (const std::invalid_argument&) {
        }
        catch (const std::out_of_range&) {
        }

        // Invalid numeric observation
        ++invalid_count;
        values.push_back(unavailable);
    }

    // Reject columns without numeric observations
    if (missing_count + invalid_count ==
        table.rows.size()) {

        throw std::invalid_argument(
            "Selected column has no valid numeric values"
        );
    }

    // Execute the selected algorithm
    Cleaning::OutlierReport report;

    if (method == "iqr") {

        report =
            Cleaning::OutlierDetector::detectIQR(
                values, 1.5
            );
    }
    else {

        report =
            Cleaning::OutlierDetector::detectZScore(
                values, 3.0
            );
    }

    // Calculate outlier percentage
    const double outlier_pct =
        report.validCount == 0
            ? 0.0
            : 100.0 * report.outliers.size()
                / report.validCount;

    // Generate JSON response
    std::ostringstream json;

    json.imbue(std::locale::classic());
    json << std::setprecision(15);

    json << "{";

    json << "\"success\":true";

    json << ",\"method\":\""
         << escape_json(method)
         << "\"";

    json << ",\"column_index\":"
         << column;

    json << ",\"column_name\":\""
         << escape_json(table.headers[column])
         << "\"";

    json << ",\"total_rows\":"
         << table.rows.size();

    json << ",\"valid_count\":"
         << report.validCount;

    json << ",\"ignored_count\":"
         << report.ignoredCount;

    json << ",\"missing_count\":"
         << missing_count;

    json << ",\"invalid_count\":"
         << invalid_count;

    json << ",\"lower_bound\":";

    write_number(json, report.lowerBound);

    json << ",\"upper_bound\":";

    write_number(json, report.upperBound);

    json << ",\"outlier_count\":"
         << report.outliers.size();

    json << ",\"outlier_pct\":";

    write_number(json, outlier_pct);

        // ============================================
    // SCATTER PLOT OBSERVATIONS
    // ============================================

    json << ",\"observations\":[";

    bool firstObservation = true;

    for (std::size_t i = 0; i < values.size(); ++i) {

        // Ignore missing and invalid observations
        if (!std::isfinite(values[i])) {
            continue;
        }

        if (!firstObservation) {
            json << ",";
        }

        firstObservation = false;

        const double value = values[i];

        const bool isOutlier =
            value < report.lowerBound ||
            value > report.upperBound;

        json << "{";

        // Preserve the current CSV data row number
        json << "\"row\":" << (i + 1);

        json << ",\"value\":";

        write_number(json, value);

        json << ",\"is_outlier\":"
             << (isOutlier ? "true" : "false");

        json << "}";
    }

    json << "]";

    // Serialize individual outliers
    json << ",\"outliers\":[";

    for (std::size_t i = 0;
         i < report.outliers.size();
         ++i) {

        if (i > 0) {
            json << ",";
        }

        const auto& outlier =
            report.outliers[i];

        json << "{";

        json << "\"row\":"
             << outlier.row;

        json << ",\"value\":";

        write_number(json, outlier.value);

        json << ",\"direction\":\""
             << (
                    outlier.value < report.lowerBound
                    ? "lower"
                    : "upper"
                )
             << "\"";

        json << "}";
    }

    json << "]";

    json << "}";

    return json.str();
}

std::string generate_sample_csv(int rows = 500) {
    std::mt19937 gen(42);
    std::uniform_real_distribution<> ad_dist(100.0, 5000.0);
    std::uniform_real_distribution<> disc_dist(0.0, 0.30);
    std::normal_distribution<> noise(0.0, 150.0);

    std::ostringstream csv;
    csv << "ad_spend,website_visits,discount_rate,conversion_rate,daily_revenue\n";
    csv << std::fixed << std::setprecision(2);

    for (int i = 0; i < rows; ++i) {
        double ad_spend = ad_dist(gen);
        double visits = ad_spend * 2.4 + std::abs(noise(gen)) * 3.0;
        double discount = disc_dist(gen);
        double conv_rate = 0.02 + (discount * 0.08) + (noise(gen) / 20000.0);
        conv_rate = std::max(0.005, std::min(0.15, conv_rate));
        double revenue = (visits * conv_rate * 85.0) * (1.0 - discount) + noise(gen);
        revenue = std::max(50.0, revenue);

        csv << ad_spend << "," << std::round(visits) << ","
            << discount << "," << conv_rate << "," << revenue << "\n";
    }
    return csv.str();
}

// Pandas-style .describe() engine + JSON serializer
std::string analyze_csv_to_json(const std::string& csv_text) {
    if (csv_text.compare(0, 8, "bplist00") == 0 || !valid_csv_text(csv_text))
        return R"({"error":"Invalid CSV: upload a plain-text UTF-8 CSV file"})";
    size_t pos = csv_text.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;
    std::vector<std::string> headers;
    if (pos == csv_text.size() || !read_csv_record(csv_text, pos, headers))
        return R"({"error":"Empty CSV or invalid header"})";
    for (auto& h : headers) {
        h = trim_cell(h);
        if (h.empty()) return R"({"error":"Empty column name"})";
    }
    size_t num_cols = headers.size();
    std::vector<std::vector<double>> numeric_cols(num_cols);
    std::vector<std::vector<std::size_t>> sampleRows(num_cols);
    std::vector<size_t> missing(num_cols, 0), invalid(num_cols, 0);
    std::vector<std::vector<std::string>> preview_rows;
    size_t total_rows = 0;
    while (pos < csv_text.size()) {
        std::vector<std::string> row;
        if (!read_csv_record(csv_text, pos, row))
            return R"({"error":"Invalid CSV quoting"})";
        if (row.size() == 1 && trim_cell(row[0]).empty() && num_cols != 1) continue;
        if (row.size() != num_cols)
            return R"({"error":"Inconsistent CSV column count"})";
        for (size_t i = 0; i < num_cols; ++i) {
            auto cell = trim_cell(row[i]);
            if (cell.empty()) { ++missing[i]; continue; }
            try {
                size_t used = 0;
                double val = std::stod(cell, &used);
                if (used == cell.size() && std::isfinite(val)) {
           // Preserve dataset row positions for visualization
           if (sampleRows[i].size() < 100) {
          sampleRows[i].push_back(total_rows + 1);
       }

          // Store the numeric observation
            numeric_cols[i].push_back(val);
                    continue;
                }
            } catch (const std::invalid_argument&) {} catch (const std::out_of_range&) {}
            ++invalid[i];
        }
        if (preview_rows.size() < 8) preview_rows.push_back(row);
        ++total_rows;
    }
    if (!total_rows) return R"({"error":"CSV contains no data rows"})";

    // Compute statistics
    std::vector<ColumnStats> stats_list;
    for (size_t i = 0; i < num_cols; ++i) {
        auto& vals = numeric_cols[i];
        if (vals.empty()) continue;

        ColumnStats st;
        st.name = headers[i];
        try {
            st.result = Analytics::Statistics::calculate(vals);
        } catch (const std::overflow_error&) {
            return R"({"error":"Numeric range too large for statistics"})";
        }
        st.result.missing = missing[i];
        st.result.invalid = invalid[i];
        st.values = std::move(vals);
        st.sampleRows = std::move(sampleRows[i]);
        stats_list.push_back(std::move(st));
    }

    // Build JSON response
    std::ostringstream json;
    json.imbue(std::locale::classic());
    json << std::setprecision(std::numeric_limits<double>::max_digits10);
    json << "{\"total_rows\":" << total_rows << ",\"headers\":[";
    for (size_t i = 0; i < headers.size(); ++i) {
        json << "\"" << escape_json(headers[i]) << "\"" << (i + 1 < headers.size() ? "," : "");
    }
    json << "],\"stats\":[";
    for (size_t i = 0; i < stats_list.size(); ++i) {
        const auto& s = stats_list[i];
        const auto& r = s.result;
        json << "{\"name\":\"" << escape_json(s.name) << "\"," 
             << "\"count\":" << r.count
             << ",\"missing\":" << r.missing
             << ",\"invalid\":" << r.invalid;
        json << ",\"mean\":"; write_number(json, r.mean);
        json << ",\"std\":"; write_number(json, r.stddev);
        json << ",\"min\":"; write_number(json, r.min);
        json << ",\"median\":"; write_number(json, r.median);
        json << ",\"max\":"; write_number(json, r.max);
        json << ",\"range\":"; write_number(json, r.range);
        json << ",\"variance\":"; write_number(json, r.variance);
        json << ",\"q1\":"; write_number(json, r.q1);
        json << ",\"q3\":"; write_number(json, r.q3);
        json << ",\"iqr\":"; write_number(json, r.iqr);
        json << ",\"p95\":"; write_number(json, r.p95);
        json << ",\"skewness\":"; write_number(json, r.skewness);
        json << ",\"kurtosis\":"; write_number(json, r.kurtosis);
        json << ",\"sample_rows\":[";

     for (std::size_t j = 0; j < s.sampleRows.size(); ++j) {
    if (j > 0) {
        json << ",";
    }

    json << s.sampleRows[j];
    }

     json << "]";
        json << ",\"sample\":[";
        size_t limit = std::min<size_t>(100, s.values.size());
        for (size_t j = 0; j < limit; ++j) {
            json << s.values[j] << (j + 1 < limit ? "," : "");
        }
        json << "]}" << (i + 1 < stats_list.size() ? "," : "");
    }
    json << "],\"preview\":[";
    for (size_t r = 0; r < preview_rows.size(); ++r) {
        json << "[";
        for (size_t c = 0; c < preview_rows[r].size(); ++c) {
            json << "\"" << escape_json(preview_rows[r][c]) << "\""
                 << (c + 1 < preview_rows[r].size() ? "," : "");
        }
        json << "]" << (r + 1 < preview_rows.size() ? "," : "");
    }
    json << "]}";
    return json.str();
}

namespace {
void error(httplib::Response& res, int status, const std::string& message) {
    res.status = status;
    res.set_content("{\"error\":\"" + escape_json(message) + "\"}", "application/json");
}
std::string bearer(const httplib::Request& req) {
    auto value = req.get_header_value("Authorization");
    return value.rfind("Bearer ", 0) == 0 ? value.substr(7) : "";
}
}

int main() {
    if (!Security::initialize()) return 1;
    const char* home = std::getenv("HOME");
    if (!home) return 1;
    Database database;
    if (!database.open(std::string(home) + "/.pulseml/pulseml.db") ||
        !database.initialize()) return 1;
    UserService users(database);
    SessionService sessions(database);
    if (!sessions.cleanupExpiredSessions()) return 1;
    std::mutex serviceMutex, rateMutex;
    using Clock = std::chrono::steady_clock;
    auto window = Clock::now();
    std::unordered_map<std::string, unsigned> attempts;
    httplib::Server svr;
    svr.set_payload_max_length(10 * 1024 * 1024);
    svr.set_read_timeout(5, 0);
    svr.set_write_timeout(5, 0);
    svr.set_pre_routing_handler([&](const httplib::Request& req, httplib::Response& res) {
        set_security_headers(res);
        if (req.path.rfind("/api/", 0) == 0) res.set_header("Cache-Control", "no-store");
        if (req.path == "/api/login" || req.path == "/api/register") {
            std::lock_guard<std::mutex> lock(rateMutex);
            if (Clock::now() - window >= std::chrono::minutes(1)) {
                attempts.clear(); window = Clock::now();
            }
            if (++attempts[req.remote_addr] > 10) {
                res.set_header("Retry-After", "60");
                error(res, 429, "Too many authentication requests");
                return httplib::Server::HandlerResponse::Handled;
            }
        }
        return httplib::Server::HandlerResponse::Unhandled;
    });
    // Serve only the intended HTML file, never the repository or database.
    auto page = [](const httplib::Request&, httplib::Response& res) {
        std::ifstream file("index.html", std::ios::binary);
        if (!file) { error(res, 404, "Frontend not found"); return; }
        std::ostringstream content; content << file.rdbuf();
        res.set_content(content.str(), "text/html; charset=utf-8");
    };
    svr.Get("/", page);
    svr.Get("/index.html", page);
    svr.Post("/api/register", [&](const httplib::Request& req, httplib::Response& res) {
        auto first = req.body.find('|');
        auto second = first == std::string::npos ? first : req.body.find('|', first + 1);
        if (req.body.size() > 512 || second == std::string::npos || !valid_csv_text(req.body)) {
            error(res, 400, "Invalid registration format"); return;
        }
        std::lock_guard<std::mutex> lock(serviceMutex);
        auto result = users.registerUser(req.body.substr(0, first), req.body.substr(first+1, second-first-1), req.body.substr(second+1));
        if (!result.success) { error(res, 400, result.message); return; }
        res.status = 201;
        res.set_content(R"({"success":true,"message":"Account created successfully"})", "application/json");
    });
    svr.Post("/api/login", [&](const httplib::Request& req, httplib::Response& res) {
        auto sep = req.body.find('|');
        if (req.body.size() > 512 || sep == std::string::npos || !valid_csv_text(req.body)) {
            error(res, 400, "Invalid credentials format"); return;
        }
        std::lock_guard<std::mutex> lock(serviceMutex);
        auto result = sessions.login(req.body.substr(0, sep), req.body.substr(sep+1));
        if (!result.success) { error(res, 401, "Invalid email or password"); return; }
        res.set_content("{\"token\":\"" + escape_json(result.token) + "\",\"email\":\"" + escape_json(result.email) + "\"}", "application/json");
    });
    svr.Post("/api/logout", [&](const httplib::Request& req, httplib::Response& res) {
        std::lock_guard<std::mutex> lock(serviceMutex);
        auto token = bearer(req);
        if (!sessions.validateSession(token)) { error(res, 401, "Unauthorized"); return; }
        if (!sessions.logout(token)) { error(res, 500, "Logout failed"); return; }
        res.set_content(R"({"success":true,"message":"Logged out"})", "application/json");
    });
    svr.Get("/api/me", [&](const httplib::Request& req, httplib::Response& res) {
        std::lock_guard<std::mutex> lock(serviceMutex);
        if (!sessions.validateSession(bearer(req))) { error(res, 401, "Unauthorized"); return; }
        res.set_content(R"({"authenticated":true})", "application/json");
    });
    svr.Post("/api/analyze", [&](const httplib::Request& req, httplib::Response& res) {
        {
            std::lock_guard<std::mutex> lock(serviceMutex);
            if (!sessions.validateSession(bearer(req))) { error(res, 401, "Unauthorized: Valid session token required"); return; }
        }
        auto result = analyze_csv_to_json(req.body);
        if (result.rfind(R"({"error":)", 0) == 0) res.status = 400;
        res.set_content(result, "application/json");
    });
    // ============================================
// PROTECTED DATA QUALITY API
// ============================================

svr.Post("/api/quality",
    [&](const httplib::Request& req,
        httplib::Response& res) {

        // Validate user session
        {
            std::lock_guard<std::mutex> lock(
                serviceMutex
            );

            if (!sessions.validateSession(
                    bearer(req)
                )) {

                error(
                    res,
                    401,
                    "Unauthorized: Valid session token required"
                );

                return;
            }
        }

        // Process CSV outside the authentication lock
        try {

            const auto table =
                parse_cleaning_csv(req.body);

            const auto result =
                quality_to_json(table);

            res.set_content(
                result,
                "application/json"
            );

        }
        catch (const std::invalid_argument& e) {

            error(res, 400, e.what());

        }
        catch (const std::exception&) {

            error(
                res,
                500,
                "Unable to generate quality report"
            );
        }
    }
);
// ============================================
// PROTECTED DATA CLEANING API
// ============================================

svr.Post("/api/clean",
    [&](const httplib::Request& req,
        httplib::Response& res) {

        // Validate authentication
        {
            std::lock_guard<std::mutex> lock(
                serviceMutex
            );

            if (!sessions.validateSession(
                    bearer(req)
                )) {

                error(
                    res,
                    401,
                    "Unauthorized: Valid session token required"
                );

                return;
            }
        }

        try {

            // Validate operation parameter
            if (!req.has_param("action")) {

                error(
                    res,
                    400,
                    "Cleaning action is required"
                );

                return;
            }

            const std::string action =
                req.get_param_value("action");

            const std::string column =
                req.has_param("column")
                    ? req.get_param_value("column")
                    : "";

            // Parse the original CSV
            auto table =
                parse_cleaning_csv(req.body);

            // Execute cleaning operation
            const auto result =
                clean_table_to_json(
                    std::move(table),
                    action,
                    column
                );

            res.set_content(
                result,
                "application/json"
            );
        }
        catch (const std::invalid_argument& e) {

            error(res, 400, e.what());

        }
        catch (const std::out_of_range&) {

            error(
                res,
                400,
                "Invalid column selection"
            );

        }
        catch (const std::overflow_error&) {

            error(
                res,
                400,
                "Numeric calculation overflow"
            );

        }
        catch (const std::exception&) {

            error(
                res,
                500,
                "Unable to complete data cleaning"
            );
        }
    }
);
// ============================================
// PROTECTED OUTLIER DETECTION API
// ============================================

svr.Post("/api/outliers",
    [&](const httplib::Request& req,
        httplib::Response& res) {

        // Validate user session
        {
            std::lock_guard<std::mutex> lock(
                serviceMutex
            );

            if (!sessions.validateSession(
                    bearer(req)
                )) {

                error(
                    res,
                    401,
                    "Unauthorized: Valid session token required"
                );

                return;
            }
        }

        try {

            if (!req.has_param("method")) {
                error(
                    res,
                    400,
                    "Detection method is required"
                );
                return;
            }

            if (!req.has_param("column")) {
                error(
                    res,
                    400,
                    "Column index is required"
                );
                return;
            }

            const std::string method =
                req.get_param_value("method");

            const std::string column =
                req.get_param_value("column");

            const auto table =
                parse_cleaning_csv(req.body);

            const auto result =
                outliers_to_json(
                    table,
                    method,
                    column
                );

            res.set_content(
                result,
                "application/json"
            );
        }
        catch (const std::invalid_argument& e) {

            error(res, 400, e.what());

        }
        catch (const std::out_of_range&) {

            error(
                res,
                400,
                "Invalid column selection"
            );

        }
        catch (const std::overflow_error&) {

            error(
                res,
                400,
                "Numeric calculation overflow"
            );

        }
        catch (const std::exception&) {

            error(
                res,
                500,
                "Unable to complete outlier detection"
            );
        }
    }
);
// ============================================
// PROTECTED CSV DOWNLOAD API
// ============================================

svr.Post("/api/export",
    [&](const httplib::Request& req,
        httplib::Response& res) {

        // Validate authentication
        {
            std::lock_guard<std::mutex> lock(
                serviceMutex
            );

            if (!sessions.validateSession(
                    bearer(req)
                )) {

                error(
                    res,
                    401,
                    "Unauthorized: Valid session token required"
                );

                return;
            }
        }

        try {

            // Reject empty requests
            if (req.body.empty()) {

                error(
                    res,
                    400,
                    "CSV data is required"
                );

                return;
            }

            // Parse the submitted cleaned CSV
            auto table =
                parse_cleaning_csv(
                    req.body,
                    true
                );

            // Validate column headers
            Cleaning::checkExportRow(
                table.headers
            );

            // Validate all data cells
            for (const auto& row : table.rows) {

                Cleaning::checkExportRow(row);
            }

            // Generate properly escaped CSV
            const std::string csv =
                Cleaning::exportCSV(
                    table.headers,
                    table.rows
                );

            // Limit generated output
            constexpr std::size_t MAX_EXPORT_SIZE =
                20 * 1024 * 1024;

            if (csv.size() > MAX_EXPORT_SIZE) {

                error(
                    res,
                    413,
                    "Export exceeds 20 MB"
                );

                return;
            }

            // Download response headers
            res.set_header(
                "Content-Disposition",
                "attachment; filename=\"pulseml-cleaned.csv\""
            );

            // Return CSV content
            res.set_content(
                csv,
                "text/csv; charset=utf-8"
            );
        }
        catch (const std::invalid_argument& e) {

            error(
                res,
                400,
                e.what()
            );
        }
        catch (const std::exception&) {

            error(
                res,
                500,
                "Unable to generate CSV export"
            );
        }
    }
);

    svr.Get("/api/sample",
    [](const httplib::Request&,
       httplib::Response& res) {

        res.set_content(
            analyze_csv_to_json(
                generate_sample_csv(1000)
            ),
            "application/json"
        );
    }
);
    std::cout << "PulseML secure authentication development server on http://localhost:8080\n";
    return svr.listen("127.0.0.1", 8080) ? 0 : 1;
}
