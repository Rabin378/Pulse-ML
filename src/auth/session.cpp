
#include "session.hpp"
#include "security.hpp"

#include <sqlite3.h>
#include <memory>
#include <ctime>
#include <exception>

namespace {

using Statement = std::unique_ptr<
    sqlite3_stmt,
    decltype(&sqlite3_finalize)
>;

Statement prepare(sqlite3* db, const char* sql) {
    sqlite3_stmt* raw = nullptr;

    int rc = sqlite3_prepare_v2(
        db, sql, -1, &raw, nullptr
    );

    Statement stmt(raw, sqlite3_finalize);

    if (rc != SQLITE_OK) {
        stmt.reset();
    }

    return stmt;
}

bool bindText(
    sqlite3_stmt* stmt,
    int index,
    const std::string& value
) {
    return sqlite3_bind_text(
        stmt,
        index,
        value.data(),
        static_cast<int>(value.size()),
        SQLITE_TRANSIENT
    ) == SQLITE_OK;
}

bool validToken(const std::string& token) {
    return token.size() == 64 &&
        token.find_first_not_of(
            "0123456789abcdef"
        ) == std::string::npos;
}

}

SessionService::SessionService(Database& db)
    : database(db) {}

LoginResult SessionService::login(
    const std::string& email,
    const std::string& password
) {
    LoginResult denied = {
        false,
        "Invalid email or password",
        "",
        ""
    };

    if (email.empty() ||
        email.size() > 254 ||
        password.empty() ||
        password.size() > 128) {

        return denied;
    }

    std::lock_guard<std::mutex> lock(mutex);

    sqlite3* db = database.getConnection();

    if (!db) {
        return {false, "Database unavailable", "", ""};
    }

    sqlite3_int64 userId;
    std::string storedHash;
    std::string storedEmail;

    // 1. Find the registered account
    {
        auto stmt = prepare(db, R"(
            SELECT id, email, password_hash
            FROM users
            WHERE email = ?;
        )");

        if (!stmt ||
            !bindText(stmt.get(), 1, email)) {

            return {false, "Login failed", "", ""};
        }

        if (sqlite3_step(stmt.get()) != SQLITE_ROW) {
            return denied;
        }

        userId = sqlite3_column_int64(
            stmt.get(), 0
        );

        const auto* emailValue =
            sqlite3_column_text(stmt.get(), 1);

        const auto* hashValue =
            sqlite3_column_text(stmt.get(), 2);

        if (!emailValue || !hashValue) {
            return denied;
        }

        storedEmail =
            reinterpret_cast<const char*>(emailValue);

        storedHash =
            reinterpret_cast<const char*>(hashValue);
    }

    // 2. Verify the password
    if (!Security::verifyPassword(
        password, storedHash
    )) {
        return denied;
    }

    try {
        // 3. Generate and hash session token
        std::string token =
            Security::generateToken();

        std::string tokenHash =
            Security::hashToken(token);

        // 4. Set expiration to 24 hours
        sqlite3_int64 expiresAt =
            static_cast<sqlite3_int64>(
                std::time(nullptr)
            ) + 86400;

        // 5. Store session in SQLite
        auto stmt = prepare(db, R"(
            INSERT INTO sessions
                (token_hash, user_id, expires_at)
            VALUES (?, ?, ?);
        )");

        if (!stmt ||
            !bindText(stmt.get(), 1, tokenHash) ||

            sqlite3_bind_int64(
                stmt.get(), 2, userId
            ) != SQLITE_OK ||

            sqlite3_bind_int64(
                stmt.get(), 3, expiresAt
            ) != SQLITE_OK) {

            return {false, "Login failed", "", ""};
        }

        if (sqlite3_step(stmt.get()) != SQLITE_DONE) {
            return {false, "Login failed", "", ""};
        }

        // 6. Return raw token to the client
        return {
            true,
            "Login successful",
            token,
            storedEmail
        };

    } catch (const std::exception&) {
        return {false, "Login failed", "", ""};
    }
}

bool SessionService::validateSession(
    const std::string& token
) {
    if (!validToken(token)) {
        return false;
    }

    std::lock_guard<std::mutex> lock(mutex);

    sqlite3* db = database.getConnection();

    if (!db) {
        return false;
    }

    std::string tokenHash =
        Security::hashToken(token);

    auto stmt = prepare(db, R"(
        SELECT user_id
        FROM sessions
        WHERE token_hash = ?
        AND expires_at >
            CAST(strftime('%s', 'now') AS INTEGER);
    )");

    if (!stmt ||
        !bindText(stmt.get(), 1, tokenHash)) {

        return false;
    }

    return sqlite3_step(stmt.get()) == SQLITE_ROW;
}

bool SessionService::logout(
    const std::string& token
) {
    if (!validToken(token)) {
        return false;
    }

    std::lock_guard<std::mutex> lock(mutex);

    sqlite3* db = database.getConnection();

    if (!db) {
        return false;
    }

    std::string tokenHash =
        Security::hashToken(token);

    auto stmt = prepare(db, R"(
        DELETE FROM sessions
        WHERE token_hash = ?;
    )");

    if (!stmt ||
        !bindText(stmt.get(), 1, tokenHash)) {

        return false;
    }

    return sqlite3_step(stmt.get()) == SQLITE_DONE;
}

bool SessionService::cleanupExpiredSessions() {
    std::lock_guard<std::mutex> lock(mutex);

    return database.execute(R"(
        DELETE FROM sessions
        WHERE expires_at <=
            CAST(strftime('%s', 'now') AS INTEGER);
    )");
}
