#pragma once

#include <cstdint>

struct Favorite {
    int64_t id         = 0;
    int64_t userId     = 0;
    int64_t threadId   = 0;
    int64_t createdAt  = 0;
};