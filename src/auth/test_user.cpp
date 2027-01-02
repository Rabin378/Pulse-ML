
#include "database.hpp"
#include "security.hpp"
#include "user.hpp"

#include <iostream>
#include <stdexcept>

void check(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }

    std::cout << "[PASS] " << message << '\n';
}

int main() {
    try {
        if (!Security::initialize()) {
            return 1;
        }

        Database database;

        if (!database.open(":memory:") ||
            !database.initialize()) {
            return 1;
        }

        UserService users(database);

        const std::string password =
            "DemoPassword@2027";

        // Test 1: Valid registration
        auto result = users.registerUser(
            "Demo User",
            "demo@example.com",
            password
        );

        check(result.success,
              "Valid registration");

        // Test 2: Duplicate email
        result = users.registerUser(
            "Another User",
            "demo@example.com",
            password
        );

        check(!result.success,
              "Duplicate email rejected");

        // Test 3: Invalid email
        result = users.registerUser(
            "Demo User",
            "invalid-email",
            password
        );

        check(!result.success,
              "Invalid email rejected");

        // Test 4: Short password
        result = users.registerUser(
            "Demo User",
            "short@example.com",
            "123"
        );

        check(!result.success,
              "Short password rejected");

        // Test 5: Empty name
        result = users.registerUser(
            "",
            "empty@example.com",
            password
        );

        check(!result.success,
              "Empty name rejected");

        // Test 6: Case-insensitive email
        result = users.registerUser(
            "Another User",
            "DEMO@example.com",
            password
        );

        check(!result.success,
              "Case-insensitive duplicate rejected");

        // Test 7: SQL injection-like input
        result = users.registerUser(
            "Robert'); DROP TABLE users;--",
            "safe@example.com",
            password
        );

        check(result.success,
              "SQL input handled safely");

        // Test 8: Check table and stored hash
        sqlite3_stmt* stmt = nullptr;

        int rc = sqlite3_prepare_v2(
            database.getConnection(),
            "SELECT password_hash FROM users "
            "WHERE email = 'demo@example.com';",
            -1, &stmt, nullptr
        );

        if (rc != SQLITE_OK) {
            sqlite3_finalize(stmt);
            throw std::runtime_error(
                "Database query failed"
            );
        }

        std::string storedHash;

        if (sqlite3_step(stmt) == SQLITE_ROW) {
            const unsigned char* value =
                sqlite3_column_text(stmt, 0);

            if (value) {
                storedHash =
                    reinterpret_cast<const char*>(value);
            }
        }

        sqlite3_finalize(stmt);

        check(
            !storedHash.empty() &&
            storedHash != password &&
            Security::verifyPassword(
                password, storedHash
            ),
            "Stored password hash verified"
        );

        std::cout
            << "\n[SUCCESS] All 8 registration tests passed!\n";

        return 0;

    } catch (const std::exception& error) {
        std::cerr << "[FAIL] "
                  << error.what() << '\n';

        return 1;
    }
}
