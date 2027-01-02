
#ifndef PULSEML_DATABASE_HPP
#define PULSEML_DATABASE_HPP

#include <sqlite3.h>
#include <string>

class Database {
private:
    sqlite3* db = nullptr;

public:
    Database() = default;
    ~Database();

    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;

    bool open(const std::string& path);
    bool initialize();
    bool execute(const std::string& sql);

    sqlite3* getConnection() const;
    void close();
};

#endif
