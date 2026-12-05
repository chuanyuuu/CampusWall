#pragma once

#include <sqlite3.h>
#include <optional>
#include <string>
#include <vector>

#include "repo/IForumRepository.hpp"

class SqliteForumRepository : public IForumRepository {
public:
    explicit SqliteForumRepository(sqlite3* db) : db_(db) {}

    int64_t create(const Forum& f, ITransaction* tx) override;
    std::optional<Forum> findById(int64_t id) override;
    std::optional<Forum> findByName(const std::string& name) override;
    std::vector<Forum> listAll() override;
    bool update(const Forum& f, ITransaction* tx) override;
    bool softDelete(int64_t id, ITransaction* tx) override;
    bool incrThreadCount(int64_t id, int delta, ITransaction* tx) override;

private:
    sqlite3* db_;
};