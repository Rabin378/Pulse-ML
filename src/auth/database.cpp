
#include "database.hpp"
#include <iostream>

Database::~Database() {
    close();
}

bool Database::open(const std::string& path) {
    if (db != nullptr) {
        return false;
    }

    if (sqlite3_open(path.c_str(), &db) != SQLITE_OK) {
        std::cerr << "Database connection failed: "
                  << sqlite3_errmsg(db) << '\n';

        close();
        return false;
    }

    sqlite3_busy_timeout(db, 5000);

    if (!execute("PRAGMA foreign_keys = ON;")) {
        close();
        return false;
    }

    std::cout << "[DATABASE] Connected successfully\n";

    return true;
}

bool Database::execute(const std::string& sql) {
    if (db == nullptr) {
        return false;
    }

    char* errorMessage = nullptr;

    int result = sqlite3_exec(
        db,
        sql.c_str(),
        nullptr,
        nullptr,
        &errorMessage
    );

    if (result != SQLITE_OK) {
        std::cerr << "[DATABASE ERROR] "
                  << (errorMessage ? errorMessage : "Unknown error")
                  << '\n';

        sqlite3_free(errorMessage);
        return false;
    }

    return true;
}

bool Database::initialize() {
    const std::string usersTable = R"(
        CREATE TABLE IF NOT EXISTS users (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            name TEXT NOT NULL,
            email TEXT NOT NULL COLLATE NOCASE UNIQUE,
            password_hash TEXT NOT NULL,
            created_at INTEGER NOT NULL
                DEFAULT (strftime('%s', 'now'))
        );
    )";

    const std::string sessionsTable = R"(
        CREATE TABLE IF NOT EXISTS sessions (
            token_hash TEXT PRIMARY KEY NOT NULL,
            user_id INTEGER NOT NULL,
            created_at INTEGER NOT NULL
                DEFAULT (strftime('%s', 'now')),
            expires_at INTEGER NOT NULL,
            FOREIGN KEY (user_id)
                REFERENCES users(id)
                ON DELETE CASCADE
        );
    )";

    if (!execute(usersTable)) {
        return false;
    }

    if (!execute(sessionsTable)) {
        return false;
    }

    if (!execute(
        "CREATE INDEX IF NOT EXISTS idx_sessions_user "
        "ON sessions(user_id);"
    )) {
        return false;
    }

    std::cout << "[DATABASE] Tables initialized successfully\n";

    return true;
}

sqlite3* Database::getConnection() const {
    return db;
}

void Database::close() {
    if (db != nullptr) {
        if (sqlite3_close(db) == SQLITE_OK) {
            db = nullptr;
            std::cout << "[DATABASE] Connection closed\n";
        }
    }
}
