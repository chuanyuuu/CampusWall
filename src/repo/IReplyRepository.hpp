#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "models/Cursor.hpp"
#include "models/Reply.hpp"
#include "db/ITransaction.hpp"

/**
 * 回复 Repo 接口。
 * parentReplyId 支持楼中楼。
 */
class IReplyRepository {
    public:
        virtual ~IReplyRepository() = default;

        virtual int64_t create(const Reply& r, ITransaction* tx = nullptr) = 0;

        virtual std::optional<Reply> findById(int64_t id) = 0;

        virtual std::vector<ReplyListItem> listByThread(int64_t threadId,
                                                        Cursor c, int limit) = 0;

        virtual bool softDelete(int64_t id, ITransaction* tx = nullptr) = 0;

        /** Re-parent active child replies when their parent reply is deleted (null = become roots). */
        virtual int reparentChildren(int64_t oldParentId,
                                     std::optional<int64_t> newParentId,
                                     ITransaction* tx = nullptr) = 0;

        virtual int64_t countByThread(int64_t threadId) = 0;

        virtual int softDeleteByForum(int64_t forumId, ITransaction* tx = nullptr) = 0;

        virtual int softDeleteByThread(int64_t threadId, ITransaction* tx = nullptr) = 0;
};