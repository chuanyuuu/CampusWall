#include <memory>
#include <iostream>
#include "db/sqlite/SqliteDatabase.hpp"
#include "db/sqlite/SqliteMigrator.hpp"
#include <drogon/drogon.h>
#include "common/Config.hpp"
#include "auth/JwtUtil.hpp"
#include "db/DatabaseFactory.hpp"
#include "filters/AuthFilter.hpp"


int main() {
    drogon::app().loadConfigFile("config/config.json");
    AppConfig appConfig = loadConfig();

    JwtUtil::init(appConfig.jwt.secret, appConfig.jwt.issuer);

    [[maybe_unused]] auto db = createDatabase(appConfig.db);

    drogon::app().registerFilter(std::make_shared<AuthFilter>());

    drogon::app().run();


    return 0;
}