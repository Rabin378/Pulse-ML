
#include "database.hpp"
#include "security.hpp"
#include "user.hpp"
#include "session.hpp"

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
        SessionService sessions(database);

        const std::string email =
            "demo@example.com";

        const std::string password =
            "DemoPassword@2027";

        // Test 1: Create account
        auto registered = users.registerUser(
            "Demo User", email, password
        );

        check(
            registered.success,
            "Test account created"
        );

        // Test 2: Correct login
        auto login = sessions.login(
            email, password
        );

        check(
            login.success,
            "Correct login accepted"
        );

        // Test 3: Incorrect password
        check(
            !sessions.login(
                email, "WrongPassword"
            ).success,
            "Incorrect password rejected"
        );

        // Test 4: Unknown account
        check(
            !sessions.login(
                "unknown@example.com", password
            ).success,
            "Unknown account rejected"
        );

        // Test 5: Secure token length
        check(
            login.token.size() == 64,
            "Secure session token generated"
        );

        // Test 6: Valid session
        check(
            sessions.validateSession(login.token),
            "Valid session accepted"
        );

        // Test 7: Invalid token
        check(
            !sessions.validateSession("fake-token"),
            "Invalid token rejected"
        );

        // Test 8: Independent sessions
        auto secondLogin = sessions.login(
            email, password
        );

        check(
            secondLogin.success &&
            secondLogin.token != login.token,
            "Independent session created"
        );

        // Test 9: Logout
        check(
            sessions.logout(login.token) &&
            !sessions.validateSession(login.token) &&
            sessions.validateSession(secondLogin.token),
            "Logout revokes only selected session"
        );

        // Test 10: Session expiration
        if (!database.execute(
            "UPDATE sessions SET expires_at = 0;"
        )) {
            return 1;
        }

        check(
            !sessions.validateSession(
                secondLogin.token
            ),
            "Expired session rejected"
        );

        // Test 11: Cleanup expired sessions
        bool cleaned =
            sessions.cleanupExpiredSessions();

        sqlite3_stmt* stmt = nullptr;

        int rc = sqlite3_prepare_v2(
            database.getConnection(),
            "SELECT COUNT(*) FROM sessions;",
            -1, &stmt, nullptr
        );

        int count = -1;

        if (rc == SQLITE_OK &&
            sqlite3_step(stmt) == SQLITE_ROW) {

            count = sqlite3_column_int(stmt, 0);
        }

        sqlite3_finalize(stmt);

        check(
            cleaned && count == 0,
            "Expired sessions removed"
        );

        std::cout
            << "\n[SUCCESS] All 11 session tests passed!\n";

        return 0;

    } catch (const std::exception& error) {
        std::cerr << "[FAIL] "
                  << error.what() << '\n';

        return 1;
    }
}
