
#include "security.hpp"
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
            std::cerr << "Security initialization failed\n";
            return 1;
        }

        std::cout << "[SECURITY] Initialized\n";

        std::string password = "Rabin@2027Demo";

        std::string hash1 =
            Security::hashPassword(password);

        std::string hash2 =
            Security::hashPassword(password);

        check(
            hash1 != password,
            "Password is hashed"
        );

        check(
            Security::verifyPassword(password, hash1),
            "Correct password accepted"
        );

        check(
            !Security::verifyPassword("WrongPassword", hash1),
            "Incorrect password rejected"
        );

        check(
            hash1 != hash2,
            "Random password salts"
        );

        std::string token1 =
            Security::generateToken();

        std::string token2 =
            Security::generateToken();

        check(
            token1.size() == 64,
            "Token length is 64"
        );

        check(
            token1 != token2,
            "Generated tokens are different"
        );

        std::string tokenHash =
            Security::hashToken(token1);

        check(
            tokenHash.size() == 64 &&
            tokenHash != token1,
            "Session token is hashed"
        );

        check(
            Security::hashToken(token1) == tokenHash,
            "Token hash is consistent"
        );

        std::cout << "\n[SUCCESS] All 8 tests passed!\n";

        return 0;

    } catch (const std::exception& error) {
        std::cerr << "[FAIL] "
                  << error.what() << '\n';

        return 1;
    }
}
