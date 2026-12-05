#include "DatabaseFactory.hpp"
#include "SqliteDatabase.hpp"
#include <stdexcept>

std::unique_ptr<IDatabase> createDatabase(const DbConfig& cfg){
    if (cfg.backend == "sqlite"){
        return std::make_unique<SqliteDatabase>(cfg.dbPath);
    } 
     throw std::invalid_argument("Unsupported database backend: " + cfg.backend);
}