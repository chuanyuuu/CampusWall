#pragma once

#include <sqlite3.h>
#include <optional>
#include <string>
#include <vector>

#include "repo/IThreadRepository.hpp"

class SqliteThreadRepository : public IThreadRepository {
public:
    explicit SqliteThreadRepository(sqlite3* db) : db_(db) {}

    int64_t create(const Thread& t, ITransaction* tx) override;
    std::optional<Thread> findById(int64_t id) override;
    std::vector<ThreadListItem> list(const ThreadListQuery& q, int64_t viewerId) override;
    std::vector<ThreadListItem> listByUser(int64_t userId, Cursor c, int limit) override;
    std::vector<ThreadListItem> listPublicByUser(int64_t userId, Cursor c, int limit) override;
    std::vector<ThreadListItem> listLikedByUser(int64_t userId, Cursor c, int limit) override;
    std::vector<ThreadListItem> listFavoritedByUser(int64_t userId, Cursor c, int limit) override;
    std::vector<ThreadListItem> search(const std::string& keyword, int64_t viewerId, std::optional<Cursor> cursor, int limit) override;
    bool softDelete(int64_t id, int64_t now, ITransaction* tx) override;
    bool incrReplyCount(int64_t id, int delta, int64_t now, ITransaction* tx) override;
    bool incrLikeCount(int64_t id, int delta, ITransaction* tx) override;
    bool incrFavoriteCount(int64_t id, int delta, ITransaction* tx) override;
    bool incrViewCount(int64_t id) override;
    int64_t countByForum(int64_t forumId) override;
    int softDeleteByForum(int64_t forumId, int64_t now, ITransaction* tx = nullptr) override;

private:
    sqlite3* db_;
};