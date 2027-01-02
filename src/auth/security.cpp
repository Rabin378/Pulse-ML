
#include "security.hpp"
#include <sodium.h>
#include <stdexcept>

namespace Security {

bool initialize() {
    return sodium_init() >= 0;
}

// Secure password hashing using Argon2id
std::string hashPassword(
    const std::string& password
) {
    char hash[crypto_pwhash_STRBYTES];

    if (crypto_pwhash_str_alg(
        hash,
        password.data(),
        password.size(),
        crypto_pwhash_OPSLIMIT_INTERACTIVE,
        crypto_pwhash_MEMLIMIT_INTERACTIVE,
        crypto_pwhash_ALG_ARGON2ID13
    ) != 0) {
        throw std::runtime_error(
            "Password hashing failed"
        );
    }

    return std::string(hash);
}

// Verify password against stored hash
bool verifyPassword(
    const std::string& password,
    const std::string& hash
) {
    return crypto_pwhash_str_verify(
        hash.c_str(),
        password.data(),
        password.size()
    ) == 0;
}

// Generate a cryptographically secure token
std::string generateToken() {
    unsigned char bytes[32];
    char hex[65];

    randombytes_buf(bytes, sizeof(bytes));

    sodium_bin2hex(
        hex,
        sizeof(hex),
        bytes,
        sizeof(bytes)
    );

    return std::string(hex);
}

// Hash session token before database storage
std::string hashToken(
    const std::string& token
) {
    unsigned char hash[crypto_hash_sha256_BYTES];

    crypto_hash_sha256(
        hash,
        reinterpret_cast<const unsigned char*>(
            token.data()
        ),
        token.size()
    );

    char hex[crypto_hash_sha256_BYTES * 2 + 1];

    sodium_bin2hex(
        hex,
        sizeof(hex),
        hash,
        sizeof(hash)
    );

    return std::string(hex);
}

}
