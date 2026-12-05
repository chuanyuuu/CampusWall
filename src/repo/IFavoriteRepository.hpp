#pragma once

#include <cstdint>

#include "models/Favorite.hpp"
#include "db/ITransaction.hpp"


class IFavoriteRepository {
    public:
        virtual ~IFavoriteRepository() = default;

        virtual bool exists(int64_t userId, int64_t threadId) = 0;

        virtual bool add(int64_t userId, int64_t threadId, int64_t now) = 0;

        virtual bool remove(int64_t userId, int64_t threadId) = 0;

        virtual int64_t countByThread(int64_t threadId) = 0;
};