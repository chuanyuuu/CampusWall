#include "auth/JwtUtil.hpp"


#include <jwt/jwt.hpp>
#include <stdexcept>

std::string JwtUtil::secret_;
std::string JwtUtil::issuer_;

void JwtUtil::init(const std::string& secret, const std::string& issuer) {
    if (secret.empty()) throw std::runtime_error("JWT secret cannot be empty");
    secret_ = secret;
    issuer_ = issuer;
}

std::string JwtUtil::generateAcessToken(int64_t userId, int role) {
    using namespace jwt::params;
    if (secret_.empty()) throw std::runtime_error("JwtUtil not initialized");

    auto now = std::chrono::system_clock::now();

    jwt::jwt_object obj{algorithm("HS256"), secret(secret_), payload({{"userId",std::to_string(userId)}, {"role", std::to_string(role)}})};

    obj.add_claim("iss", issuer_);
    obj.add_claim("iat", now);
    obj.add_claim("exp", now + std::chrono::hours(24));

    return obj.signature();
}


std::optional<JwtUtil::Claims> JwtUtil::verifyAccessToken(const std::string& token){
    using namespace jwt::params;
    if (secret_.empty()) throw std::runtime_error("JwtUtil not initialized");

    try {
        auto decoded = jwt::decode(
            token, 
            algorithms({"HS256"}), 
            secret(secret_), 
            issuer(issuer_)
        );

        Claims claims;
        claims.userId = std::stoll(decoded.payload().get_claim_value<std::string>("userId"));
        claims.role   = std::stoi(decoded.payload().get_claim_value<std::string>("role"));
        return claims;

    }catch (...){
        return std::nullopt;
    }
}