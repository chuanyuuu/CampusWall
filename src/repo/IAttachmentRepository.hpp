#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "models/Attachment.hpp"
#include "db/ITransaction.hpp"

/**
 * 附件 Repo 接口。
 *
 * 状态机：
 *   status=0 上传中  ->  confirm ->  1 就绪  ->  发帖绑定  ->  2 已绑定
 *   任一阶段失败 -> 3 失败，或保持原状态由孤儿清理处理。
 *
 * 守卫：
 *   findPending  : status=0
 *   findForBind  : status=1 AND thread_id IS NULL
 *   markReady    : WHERE status=0（幂等）
 *   bindToThread : WHERE status=1 AND thread_id IS NULL（防抢绑）
 */
class IAttachmentRepository {
    public:
        virtual ~IAttachmentRepository() = default;

        // ---- 上传阶段 ----
        virtual int64_t createPlaceholder(const Attachment& a,
                                        ITransaction* tx = nullptr) = 0;

        virtual std::vector<AttachmentBrief> findPending(
            int64_t userId, const std::vector<int64_t>& ids) = 0;

        virtual int markReady(int64_t userId,
                            const std::vector<int64_t>& ids,
                            int64_t now) = 0;

        // ---- 发帖绑定 ----
        virtual std::vector<AttachmentBrief> findForBind(
            int64_t userId, const std::vector<int64_t>& ids) = 0;

        virtual int bindToThread(int64_t threadId, int64_t userId,
                                const std::vector<int64_t>& ids,
                                int64_t now, ITransaction* tx = nullptr) = 0;

        // ---- 读 ----
        virtual std::vector<Attachment> findByThread(int64_t threadId) = 0;
        virtual std::optional<Attachment> findById(int64_t id) = 0;
        virtual std::optional<std::string> findCoverKey(int64_t threadId) = 0;

        // ---- 清理 ----
        virtual std::vector<Attachment> findOrphans(int64_t beforeTs, int limit) = 0;
        virtual bool hardDelete(int64_t id, ITransaction* tx = nullptr) = 0;
        virtual int softDeleteByForum(int64_t forumId, int64_t now, 
                                  ITransaction* tx = nullptr) = 0;
        virtual int softDeleteByThread(int64_t threadId, int64_t now,
                               ITransaction* tx = nullptr) = 0;
};