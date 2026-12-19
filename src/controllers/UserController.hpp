#pragma once
#include "db/IDatabase.hpp"
#include <drogon/HttpController.h>
#include <drogon/HttpRequest.h>
#include <functional>
using Callback = std::function<void(const drogon::HttpRequestPtr&)>;
class UserController : public drogon::HttpController<UserController,false>{
    public:
        explicit UserController(IDatabase& db) : db_(db){}
        
    private:
        IDatabase& db_;
};