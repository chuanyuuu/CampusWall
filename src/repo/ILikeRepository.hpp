#pragma once

#include <cstdint>

class ILikeRepository {
    public:
        virtual ~ILikeRepository() = default;

        virtual bool exists(int64_t userId, int targetType, int64_t targetId) = 0;

        virtual bool add(int64_t userId, int targetType,
                        int64_t targetId, int64_t now) = 0;

        virtual bool remove(int64_t userId, int targetType, int64_t targetId) = 0;

        virtual int64_t countByTarget(int targetType, int64_t targetId) = 0;
};