#include "auth/JwtUtil.hpp"
#include <jwt/jwt.hpp>
#include <chrono>
#include <stdexcept>

std::string JwtUtil::secret_;
std::string JwtUtil::issuer_;

void JwtUtil::init(const std::string& secret, const std::string& issuer) {
    if (secret.empty()) throw std::runtime_error("JWT secret cannot be empty");
    secret_ = secret;
    issuer_ = issuer;
}

std::string JwtUtil::generateAccessToken(int64_t userId, int role) {
    using namespace jwt::params;
    jwt::jwt_object obj{
        algorithm("HS256"), 
        secret(secret_),
        payload({{"userId", std::to_string(userId)}, 
                 {"role", std::to_string(role)},
                 {"type", "access"}}) 
    };
    obj.add_claim("iss", issuer_);
    obj.add_claim("iat", std::chrono::system_clock::now());
    obj.add_claim("exp", std::chrono::system_clock::now() + std::chrono::hours(2)); // 2小时过期
    return obj.signature();
}

std::string JwtUtil::generateRefreshToken(int64_t userId) {
    using namespace jwt::params;
    jwt::jwt_object obj{
        algorithm("HS256"), 
        secret(secret_),
        payload({{"userId", std::to_string(userId)}, 
                 {"type", "refresh"}}) 
    };
    obj.add_claim("iss", issuer_);
    obj.add_claim("iat", std::chrono::system_clock::now());
    obj.add_claim("exp", std::chrono::system_clock::now() + std::chrono::hours(24 * 7)); // 7天过期
    return obj.signature();
}

std::optional<JwtUtil::Claims> JwtUtil::verifyAccessToken(const std::string& token) {
    using namespace jwt::params;
    try {
        auto dec_obj = jwt::decode(token, algorithms({"HS256"}), secret(secret_), issuer(issuer_));
        
        if (dec_obj.payload().get_claim_value<std::string>("type") != "access") return std::nullopt;

        Claims c;
        c.userId = std::stoll(dec_obj.payload().get_claim_value<std::string>("userId"));
        c.role   = std::stoi(dec_obj.payload().get_claim_value<std::string>("role"));
        return c;
    } catch (...) {
        return std::nullopt;
    }
}

std::optional<int64_t> JwtUtil::verifyRefreshToken(const std::string& token) {
    using namespace jwt::params;
    try {
        auto dec_obj = jwt::decode(token, algorithms({"HS256"}), secret(secret_), issuer(issuer_));
        
        if (dec_obj.payload().get_claim_value<std::string>("type") != "refresh") return std::nullopt;

        return std::stoll(dec_obj.payload().get_claim_value<std::string>("userId"));
    } catch (...) {
        return std::nullopt;
    }
}