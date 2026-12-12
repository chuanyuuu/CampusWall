#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "models/Cursor.hpp"
#include "models/Thread.hpp"
#include "db/ITransaction.hpp"

/**
 * 帖子列表查询条件。
 * forumId = -1 表示不按版块过滤（未来扩展用）。
 */
struct ThreadListQuery {
    int64_t                forumId = -1;
    std::optional<Cursor>  cursor;           // 无游标 = 从最新开始
    int                    limit   = 20;
};

/**
 * 主题 Repo 接口。
 * content 里存 attachment:id 占位，不存 URL。
 */
class IThreadRepository {
    public:
        virtual ~IThreadRepository() = default;

        // ---- 写 ----
        virtual int64_t create(const Thread& t, ITransaction* tx = nullptr) = 0;
        virtual bool softDelete(int64_t id, int64_t now,
                                ITransaction* tx = nullptr) = 0;
        virtual bool incrReplyCount(int64_t id, int delta, int64_t now,
                                    ITransaction* tx = nullptr) = 0;
        virtual bool incrLikeCount(int64_t id, int delta,
                                ITransaction* tx = nullptr) = 0;
        virtual bool incrViewCount(int64_t id) = 0;

        // ---- 读 ----
        virtual std::optional<Thread> findById(int64_t id) = 0;

        virtual std::vector<ThreadListItem> list(const ThreadListQuery& q,
                                                int64_t viewerId) = 0;

        virtual std::vector<ThreadListItem> listByUser(int64_t userId,
                                                    Cursor c, int limit) = 0;
        virtual std::vector<ThreadListItem> listLikedByUser(int64_t userId,
                                                            Cursor c, int limit) = 0;
        virtual std::vector<ThreadListItem> listFavoritedByUser(int64_t userId,
                                                                Cursor c, int limit) = 0;
        virtual std::vector<ThreadListItem> search(const std::string& keyword, int64_t viewerId, 
                                                   std::optional<Cursor> cursor, int limit) = 0;
        virtual int softDeleteByForum(int64_t forumId, int64_t now, 
                                  ITransaction* tx = nullptr) = 0;
        virtual int64_t countByForum(int64_t forumId) = 0;
};