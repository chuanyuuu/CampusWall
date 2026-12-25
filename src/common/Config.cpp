#include "common/Config.hpp"

#include <jsoncpp/json/json.h>
#include <drogon/drogon.h>
#include <stdexcept>

namespace {

std::string readString(const Json::Value& object, const char* key, const std::string& fallback = {}) {
    if (!object.isObject() || !object.isMember(key)) return fallback;
    const Json::Value& value = object[key];
    return value.isString() ? value.asString() : fallback;
}

uint64_t readTemplateId(const Json::Value& value) {
    if (value.isString()) {
        try {
            std::size_t used = 0;
            const std::string text = value.asString();
            const unsigned long long parsed = std::stoull(text, &used, 10);
            if (used == text.size()) return static_cast<uint64_t>(parsed);
        } catch (...) {
            return 0;
        }
        return 0;
    }
    if (value.isNumeric()) {
        if (value.isInt64() && value.asInt64() < 0) return 0;
        return static_cast<uint64_t>(value.asUInt64());
    }
    return 0;
}

}  // namespace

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

        // 注册邮箱验证码开关：custom_config.auth.requireEmailCode（默认 true）。
        if (cfg.isMember("auth") && cfg["auth"].isObject() &&
            cfg["auth"].isMember("requireEmailCode") &&
            cfg["auth"]["requireEmailCode"].isBool()) {
            appConfig.auth.requireEmailCode = cfg["auth"]["requireEmailCode"].asBool();
        }

        // Mail / Tencent Cloud SES settings live under custom_config.tencentsdk.
        if (cfg.isMember("tencentsdk") && cfg["tencentsdk"].isObject()) {
            const Json::Value& mail = cfg["tencentsdk"];
            appConfig.mail.secretId = readString(mail, "secretId");
            appConfig.mail.secretKey = readString(mail, "secretKey");
            const std::string region = readString(mail, "region", "ap-hongkong");
            appConfig.mail.region = region.empty() ? "ap-hongkong" : region;
            appConfig.mail.fromEmail = readString(mail, "fromEmail");
            appConfig.mail.replyTo = readString(mail, "replyTo");
            if (mail.isMember("defaultTemplateId")) {
                appConfig.mail.defaultTemplateId = readTemplateId(mail["defaultTemplateId"]);
            }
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