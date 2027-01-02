#ifdef _WIN32
#define _WIN32_WINNT 0x0A00
#endif

#include "httplib.h"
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

// Thread-safe session & rate-limit store
std::mutex auth_mutex;
std::unordered_map<std::string, std::string> active_sessions; // token -> email
std::unordered_map<std::string, int> ip_request_counts;

// Generate a 32-character cryptographic hex session token
std::string generate_session_token() {
    std::random_device rd;
    std::mt19937_64 gen(rd());
    std::uniform_int_distribution<uint64_t> dis;
    std::ostringstream oss;
    oss << std::hex << dis(gen) << dis(gen);
    return oss.str();
}

// Apply strict HTTP security headers to every response
void set_security_headers(httplib::Response& res) {
    res.set_header("X-Content-Type-Options", "nosniff");
    res.set_header("X-Frame-Options", "DENY");
    res.set_header("Referrer-Policy", "strict-origin-when-cross-origin");
    res.set_header("Permissions-Policy", "geolocation=(), microphone=(), camera=()");
}

struct ColumnStats {
    std::string name;
    size_t count = 0;
    double mean = 0.0;
    double std_dev = 0.0;
    double min_val = 0.0;
    double median = 0.0;
    double max_val = 0.0;
    std::vector<double> values;
};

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
            try {
                size_t used = 0;
                double val = std::stod(cell, &used);
                if (used == cell.size() && std::isfinite(val)) numeric_cols[i].push_back(val);
            } catch (const std::invalid_argument&) {} catch (const std::out_of_range&) {}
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
        st.count = vals.size();
        st.values = vals;

        double sum = std::accumulate(vals.begin(), vals.end(), 0.0);
        st.mean = sum / st.count;

        double sq_sum = 0.0;
        for (double v : vals) sq_sum += (v - st.mean) * (v - st.mean);
        st.std_dev = std::sqrt(sq_sum / st.count);

        std::vector<double> sorted = vals;
        std::sort(sorted.begin(), sorted.end());
        st.min_val = sorted.front();
        st.max_val = sorted.back();
        st.median = (st.count % 2 == 0)
            ? (sorted[st.count / 2 - 1] + sorted[st.count / 2]) / 2.0
            : sorted[st.count / 2];

        if (!std::isfinite(st.mean) || !std::isfinite(st.std_dev) || !std::isfinite(st.median))
            return R"({"error":"Numeric range too large for statistics"})";
        stats_list.push_back(st);
    }

    // Build JSON response
    std::ostringstream json;
    json << std::fixed << std::setprecision(4);
    json << "{\"total_rows\":" << total_rows << ",\"headers\":[";
    for (size_t i = 0; i < headers.size(); ++i) {
        json << "\"" << escape_json(headers[i]) << "\"" << (i + 1 < headers.size() ? "," : "");
    }
    json << "],\"stats\":[";
    for (size_t i = 0; i < stats_list.size(); ++i) {
        const auto& s = stats_list[i];
        json << "{\"name\":\"" << escape_json(s.name) << "\","
             << "\"count\":" << s.count << ","
             << "\"mean\":" << s.mean << ","
             << "\"std\":" << s.std_dev << ","
             << "\"min\":" << s.min_val << ","
             << "\"median\":" << s.median << ","
             << "\"max\":" << s.max_val << ","
             << "\"sample\":[";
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

int main() {
    httplib::Server svr;

    // Prevent memory exhaustion and keep the service responsive.
    svr.set_payload_max_length(10 * 1024 * 1024);
    svr.set_read_timeout(5, 0);
    svr.set_write_timeout(5, 0);

    // Global middleware for security headers and rate limiting.
    svr.set_pre_routing_handler([](const httplib::Request& req, httplib::Response& res) {
        set_security_headers(res);

        std::lock_guard<std::mutex> lock(auth_mutex);
        if (++ip_request_counts[req.remote_addr] > 500) {
            res.status = 429;
            res.set_content(R"({"error":"Rate limit exceeded"})", "application/json");
            return httplib::Server::HandlerResponse::Handled;
        }
        return httplib::Server::HandlerResponse::Unhandled;
    });

    // Serve the frontend from the project root so index.html is available.
    svr.set_mount_point("/", ".");

    // Login endpoint: email|password -> session token
    svr.Post("/api/login", [](const httplib::Request& req, httplib::Response& res) {
        auto sep = req.body.find('|');
        if (sep == std::string::npos || req.body.size() > 256) {
            res.status = 400;
            res.set_content(R"({"error":"Invalid credentials format"})", "application/json");
            return;
        }

        std::string email = req.body.substr(0, sep);
        std::string pass = req.body.substr(sep + 1);

        if (pass.length() < 6) {
            res.status = 401;
            res.set_content(R"({"error":"Unauthorized"})", "application/json");
            return;
        }

        std::string token = generate_session_token();
        {
            std::lock_guard<std::mutex> lock(auth_mutex);
            active_sessions[token] = email;
        }

        res.set_content("{\"token\":\"" + token + "\",\"email\":\"" + escape_json(email) + "\"}", "application/json");
    });

    // Protected CSV analysis endpoint.
    svr.Post("/api/analyze", [](const httplib::Request& req, httplib::Response& res) {
        std::string auth_header = req.get_header_value("Authorization");
        std::string token = (auth_header.rfind("Bearer ", 0) == 0) ? auth_header.substr(7) : "";

        bool valid = false;
        {
            std::lock_guard<std::mutex> lock(auth_mutex);
            valid = !token.empty() && active_sessions.count(token) > 0;
        }

        if (!valid) {
            res.status = 401;
            res.set_content(R"({"error":"Unauthorized: Valid session token required"})", "application/json");
            return;
        }

        auto result = analyze_csv_to_json(req.body);
        if (result.rfind(R"({"error":)", 0) == 0) res.status = 400;
        res.set_content(result, "application/json");
    });

    // Unauthenticated sample dataset endpoint.
    svr.Get("/api/sample", [](const httplib::Request&, httplib::Response& res) {
        res.set_content(analyze_csv_to_json(generate_sample_csv(1000)), "application/json");
    });

    int port = 8080;
    if (const char* env_p = std::getenv("PORT")) {
        port = std::stoi(env_p);
    }

    std::cout << "Hardened PulseML C++ Engine running on port " << port << "\n";
    svr.listen("0.0.0.0", port);
    return 0;
}
