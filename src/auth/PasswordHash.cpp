#include "auth/PasswordHash.hpp"

#include <openssl/rand.h>
#include <openssl/sha.h>
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace{
    std::string toHex(const unsigned char* data,size_t len){
        std::ostringstream oss;
        for (size_t i = 0; i < len; ++i) {
            oss << std::hex << std::setw(2) << std::setfill('0') << (int)data[i];
        }
        return oss.str();
    }
}

std::string PasswordHash::generateSalt(){
    unsigned char salt[16];
    if (RAND_bytes(salt,sizeof(salt)) != 1) throw std::runtime_error("RAND_bytes failed");
    return toHex(salt,sizeof(salt));
}   

std::string PasswordHash::hashPassword(const std::string& password, const std::string& salt){
    std::string input = salt + password;
    unsigned char hash[SHA256_DIGEST_LENGTH];
    SHA256(reinterpret_cast<const unsigned char*>(input.c_str()), input.size(), hash);
    return toHex(hash,sizeof(hash));
}

bool PasswordHash::verifyPassword(const std::string& password, const std::string& salt, const std::string& hash){
    return hashPassword(password,salt) == hash;
}