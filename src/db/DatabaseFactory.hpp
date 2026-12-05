#pragma once

#include <memory>
#include <string>
#include "IDatabase.hpp"

struct DbConfig{
    std::string backend = "sqlite";
    std::string dbPath = "campuswall.db";

    std::string host;
    int         port  = 3306;
    std::string user;
    std::string password;
    std::string database;
    int         poolSize = 10;
};


std::unique_ptr<IDatabase> createDatabase(const DbConfig& cfg);