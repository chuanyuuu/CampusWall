#pragma once

#include <string>
#include <cstdint>

struct DbConfig {
    std::string backend    = "sqlite";
    std::string sqlitePath = "campus.db";
};

struct JwtConfig {
    std::string secret;
    std::string issuer = "campus-wall";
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
    MinioConfig minio;
};

AppConfig loadConfig();