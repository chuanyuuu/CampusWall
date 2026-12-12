#include "common/Config.hpp"

#include <jsoncpp/json/json.h>
#include <drogon/drogon.h>
#include <stdexcept>

    AppConfig loadConfig() {
        auto& cfg = drogon::app().getCustomConfig();
        
        if (cfg.isNull()) {
            throw std::runtime_error("config.json is missing or custom_config is not defined.");
        }

        AppConfig appConfig;

        if (cfg["db"].isMember("backend")) {
            appConfig.db.backend = cfg["db"]["backend"].asString();
        }
        if (cfg["db"].isMember("sqlite_path")) {
            appConfig.db.sqlitePath = cfg["db"]["sqlite_path"].asString();
        }

        if (cfg["jwt"].isMember("secret")) {
            appConfig.jwt.secret = cfg["jwt"]["secret"].asString();
        }
        if (cfg["jwt"].isMember("issuer")) {
            appConfig.jwt.issuer = cfg["jwt"]["issuer"].asString();
        }
        
        if (appConfig.jwt.secret.empty() || appConfig.jwt.secret == "CHANGE_ME_TO_A_STRONG_RANDOM_STRING") {
            throw std::runtime_error("JWT secret is invalid, please change it in config.json");
        }

        if (cfg["minio"].isMember("endpoint")) {
            appConfig.minio.endpoint = cfg["minio"]["endpoint"].asString();
            appConfig.minio.accessKey = cfg["minio"]["access_key"].asString();
            appConfig.minio.secretKey = cfg["minio"]["secret_key"].asString();
            appConfig.minio.bucket = cfg["minio"]["bucket"].asString();
            appConfig.minio.useHttps = cfg["minio"]["use_https"].asBool();
            appConfig.minio.baseUrl = cfg["minio"]["base_url"].asString();
        }

        return appConfig;
    }