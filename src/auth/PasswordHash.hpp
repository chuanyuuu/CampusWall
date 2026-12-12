#pragma once

#include <string>

class PasswordHash{
    public:
        static std::string generateSalt();

        static std::string hashPassowrd(const std::string& password, const std::string& salt);

        static bool verifyPassword(const std::string& password, const std::string& salt, const std::string& hash);
};