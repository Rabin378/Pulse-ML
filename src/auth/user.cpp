
#include "user.hpp"
#include "security.hpp"

#include <sqlite3.h>
#include <regex>
#include <memory>
#include <iostream>

UserService::UserService(Database& db)
    : database(db) {}

bool UserService::validEmail(
    const std::string& email
) {
    static const std::regex pattern(
        R"(^[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[A-Za-z]{2,}$)"
    );

    return email.size() <= 254 &&
           std::regex_match(email, pattern);
}

RegisterResult UserService::registerUser(
    const std::string& name,
    const std::string& email,
    const std::string& password
) {
    // 1. Validate user input
    if (name.empty() ||
        name.size() > 100 ||
        name.find_first_not_of(" \t\r\n") ==
            std::string::npos ||
        name.find('\0') != std::string::npos) {

        return {false, "Invalid name"};
    }

    if (!validEmail(email)) {
        return {false, "Invalid email address"};
    }

    if (password.size() < 15 ||
        password.size() > 128) {

        return {
            false,
            "Password must contain 15-128 bytes"
        };
    }

    // 2. Hash password
    std::string passwordHash;

    try {
        passwordHash =
            Security::hashPassword(password);
    } catch (const std::exception&) {
        return {false, "Registration failed"};
    }

    // 3. Prepare SQL statement
    sqlite3* db = database.getConnection();

    if (!db) {
        return {false, "Database unavailable"};
    }

    const char* sql = R"(
        INSERT INTO users
            (name, email, password_hash)
        VALUES (?, ?, ?);
    )";

    sqlite3_stmt* rawStatement = nullptr;

    int prepareResult = sqlite3_prepare_v2(
        db, sql, -1, &rawStatement, nullptr
    );

    // Automatically release the statement
    std::unique_ptr<
        sqlite3_stmt,
        decltype(&sqlite3_finalize)
    > stmt(rawStatement, sqlite3_finalize);

    if (prepareResult != SQLITE_OK) {
        return {false, "Registration failed"};
    }

    // 4. Bind values safely
    if (
        sqlite3_bind_text(
            stmt.get(), 1, name.c_str(),
            -1, SQLITE_TRANSIENT
        ) != SQLITE_OK ||

        sqlite3_bind_text(
            stmt.get(), 2, email.c_str(),
            -1, SQLITE_TRANSIENT
        ) != SQLITE_OK ||

        sqlite3_bind_text(
            stmt.get(), 3, passwordHash.c_str(),
            -1, SQLITE_TRANSIENT
        ) != SQLITE_OK
    ) {
        return {false, "Registration failed"};
    }

    // 5. Execute the statement
    int result = sqlite3_step(stmt.get());

    if (result == SQLITE_DONE) {
        return {
            true,
            "Account created successfully"
        };
    }

    if (sqlite3_extended_errcode(db) ==
        SQLITE_CONSTRAINT_UNIQUE) {

        return {
            false,
            "Email already registered"
        };
    }

    return {false, "Registration failed"};
}
