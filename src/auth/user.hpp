
#ifndef PULSEML_USER_HPP
#define PULSEML_USER_HPP

#include "database.hpp"
#include <string>

struct RegisterResult {
    bool success;
    std::string message;
};

class UserService {
private:
    Database& database;

    bool validEmail(const std::string& email);

public:
    explicit UserService(Database& db);

    RegisterResult registerUser(
        const std::string& name,
        const std::string& email,
        const std::string& password
    );
};

#endif
