
#include "database.hpp"
#include <cstdlib>
#include <iostream>
#include <string>

int main() {
    const char* home = std::getenv("HOME");

    if (!home) {
        std::cerr << "HOME directory not found\n";
        return 1;
    }

    Database database;

    std::string path =
        std::string(home) + "/.pulseml/pulseml.db";

    if (!database.open(path)) {
        return 1;
    }

    if (!database.initialize()) {
        return 1;
    }

    std::cout << "[SUCCESS] Database is ready!\n";

    return 0;
}
