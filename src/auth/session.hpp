
#ifndef PULSEML_SESSION_HPP
#define PULSEML_SESSION_HPP

#include "database.hpp"
#include <string>
#include <mutex>

struct LoginResult {
    bool success;
    std::string message;
    std::string token;
    std::string email;
};

class SessionService {
private:
    Database& database;
    std::mutex mutex;

public:
    explicit SessionService(Database& db);

    LoginResult login(
        const std::string& email,
        const std::string& password
    );

    bool validateSession(
        const std::string& token
    );

    bool logout(
        const std::string& token
    );

    bool cleanupExpiredSessions();
};

#endif
