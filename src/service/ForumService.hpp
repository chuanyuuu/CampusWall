#pragma once
#include <db/IDatabase.hpp>

class ForumService{
    public:
        explicit ForumService(IDatabase& db) : db_(db) {}
        
        
        int64_t createForum(const int64_t userId,const std::string& name, const std::string& description, int postRoleMin = 0);
        int64_t deleteForum(const int64_t userId,const std::string& name);
    private:
        IDatabase& db_;
};