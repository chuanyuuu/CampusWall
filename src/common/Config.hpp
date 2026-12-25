#pragma once

#include <string>
#include "common/MailSender.h"

struct DbConfig {
    std::string backend    = "sqlite";
    std::string sqlitePath = "campus.db";
};

struct JwtConfig {
    std::string secret;
    std::string issuer = "campus-wall";
};

struct AuthConfig {
    // 注册是否必须填写邮箱验证码；false 时关闭邮箱验证码流程（注册接口忽略 code）。
    bool requireEmailCode = true;
};

struct MinioConfig {
    std::string endpoint;
    std::string accessKey;
    std::string secretKey;
    std::string bucket;
    bool        useHttps = false;
    std::string baseUrl;  
};

struct AppConfig {
    DbConfig    db;
    JwtConfig   jwt;
    AuthConfig  auth;
    MinioConfig minio;
    campuswall::MailConfig mail;
};

AppConfig loadConfig();