
#ifndef PULSEML_SECURITY_HPP
#define PULSEML_SECURITY_HPP

#include <string>

namespace Security {

    bool initialize();

    std::string hashPassword(
        const std::string& password
    );

    bool verifyPassword(
        const std::string& password,
        const std::string& hash
    );

    std::string generateToken();

    std::string hashToken(
        const std::string& token
    );

}

#endif
