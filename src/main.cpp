#include <iostream>
#include "db/sqlite/SqliteDatabase.hpp"
#include "db/sqlite/SqliteMigrator.hpp"


int main() {
    SqliteDatabase db(cfg.sqlitePath);  
    SqliteMigrator migrator(db.conn()); 
    migrator.run({
        "sql/sqlite/001_init.sql",
        "sql/sqlite/002_index.sql",
        "sql/sqlite/003_seed_forums.sql",
    });
    return 0;
}