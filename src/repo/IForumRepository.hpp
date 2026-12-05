#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "models/Forum.hpp"
#include "db/ITransaction.hpp"


class IForumRepository {
    public:
        virtual ~IForumRepository() = default;

        virtual int64_t create(const Forum& f, ITransaction* tx = nullptr) = 0;

        virtual std::optional<Forum> findById(int64_t id) = 0;
        virtual std::optional<Forum> findByName(const std::string& name) = 0;
        virtual std::vector<Forum> listAll() = 0;

        virtual bool update(const Forum& f, ITransaction* tx = nullptr) = 0;
        virtual bool softDelete(int64_t id, ITransaction* tx = nullptr) = 0;

        virtual bool incrThreadCount(int64_t id, int delta,
                                    ITransaction* tx = nullptr) = 0;
};