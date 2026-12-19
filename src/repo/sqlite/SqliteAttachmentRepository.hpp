#pragma once

#include <sqlite3.h>
#include <optional>
#include <string>
#include <vector>

#include "repo/IAttachmentRepository.hpp"

class SqliteAttachmentRepository : public IAttachmentRepository {
public:
    explicit SqliteAttachmentRepository(sqlite3* db) : db_(db) {}

    int64_t createPlaceholder(const Attachment& a, ITransaction* tx) override;
    std::vector<AttachmentBrief> findPending(int64_t userId,
                                             const std::vector<int64_t>& ids) override;
    std::vector<AttachmentBrief> findForBind(int64_t userId,
                                             const std::vector<int64_t>& ids) override;
    int markReady(int64_t userId, const std::vector<int64_t>& ids, int64_t now) override;
    int bindToThread(int64_t threadId, int64_t userId,
                     const std::vector<int64_t>& ids,
                     int64_t now, ITransaction* tx) override;
    std::vector<Attachment> findByThread(int64_t threadId) override;
    std::optional<Attachment> findById(int64_t id) override;
    std::optional<std::string> findCoverKey(int64_t threadId) override;
    std::vector<Attachment> findOrphans(int64_t beforeTs, int limit) override;
    bool hardDelete(int64_t id, ITransaction* tx) override;
    int softDeleteByForum(int64_t forumId, int64_t now, ITransaction* tx = nullptr) override;
    int softDeleteByThread(int64_t threadId, int64_t now, ITransaction* tx = nullptr) override;

private:
    std::vector<AttachmentBrief> findBrief(int64_t userId,
                                           const std::vector<int64_t>& ids,
                                           int status);

    sqlite3* db_;
};