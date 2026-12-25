#pragma once

#include <sqlite3.h>
#include <optional>
#include <vector>

#include "repo/IReplyRepository.hpp"

class SqliteReplyRepository : public IReplyRepository {
public:
    explicit SqliteReplyRepository(sqlite3* db) : db_(db) {}

    int64_t create(const Reply& r, ITransaction* tx) override;
    std::optional<Reply> findById(int64_t id) override;
    std::vector<ReplyListItem> listByThread(int64_t threadId, Cursor c, int limit) override;
    int softDeleteByThread(int64_t threadId, ITransaction* tx = nullptr) override;
    bool softDelete(int64_t id, ITransaction* tx) override;
    int reparentChildren(int64_t oldParentId, std::optional<int64_t> newParentId, ITransaction* tx = nullptr) override;
    int64_t countByThread(int64_t threadId) override;
    int softDeleteByForum(int64_t forumId, ITransaction* tx = nullptr) override;
private:
    sqlite3* db_;
};
