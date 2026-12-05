#pragma once

#include <cstdint>
#include <string>

struct Forum {
    int64_t     id           = 0;
    std::string name;
    std::string description;
    int         sortOrder    = 0;     
    int         postRoleMin  = 0;
    int64_t     threadCount  = 0;    
    int64_t     postCount    = 0;
    int         isDeleted    = 0;
    int64_t     createdAt    = 0;
    int64_t     updatedAt    = 0;
};