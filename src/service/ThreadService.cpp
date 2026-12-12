#include "service/ThreadService.hpp"
#include "common/Logger.hpp"
#include "common/Time.hpp"
#include <cstdint>
#include <exception>
#include <stdexcept>
#include <sys/types.h>


std::vector<ThreadItemDTO> ThreadService::listThreads(int64_t forumId,int64_t viewerId, std::optional<Cursor> cursor, int limit){
    LOG_INFO << "查询帖子列表: forumId = " << forumId << " limit = " << limit;

 ThreadListQuery query;
    query.forumId = forumId;
    query.cursor = cursor;
    query.limit = limit;

    auto items = db_.threads().list(query, viewerId);
    return buildDTOs(items, viewerId);
    
}

std::vector<ThreadItemDTO> ThreadService::searchThreads(const std::string &keyword, int64_t viewerId, std::optional<Cursor> cursor, int limit){
    if (keyword.empty())
        throw std::invalid_argument("搜索关键词不能为空");
    LOG_INFO << "搜索帖子: keyword = " << keyword << " viewerId = " << viewerId;
    auto items = db_.threads().search(keyword, viewerId, cursor, limit);
    return buildDTOs(items, viewerId);
}

int64_t ThreadService::createThread(int64_t userId, int64_t forumId,
                                    const std::string &title, const std::string &content,
                                    bool requestIsAnonymous,
                                    const std::vector<int64_t> &attachmentIds) {
    LOG_INFO << "发帖请求: userId = " << userId << " forumId = " << forumId;
    if (title.empty() || title.length() > 100)
        throw std::invalid_argument("标题不能为空且不能超过100字");
    if (content.empty() || content.length() > 20000)
        throw std::invalid_argument("正文不能为空且不能超过2万字");
    if (attachmentIds.size() > 9)
        throw std::invalid_argument("一次最多只能上传9个附件");

    Thread t;
    t.forumId   = forumId;
    t.userId    = userId;
    t.title     = title;
    t.createdAt = timeutil::now();
    t.updatedAt = t.createdAt;          

    if (userId == 0) {
        if (!attachmentIds.empty()) {
            LOG_WARN << "游客发帖被拒绝: 尝试携带附件";
            throw std::runtime_error("游客无法上传图片/附件，请登录后再试");
        }
        t.isAnonymous = 1;
    } else {
        t.isAnonymous = requestIsAnonymous ? 1 : 0;
    }

    auto tx = db_.beginTransaction();
    try {
        if (!attachmentIds.empty()) {
            auto briefs = db_.attachments().findForBind(userId, attachmentIds);
            if (briefs.size() != attachmentIds.size()) {
                throw std::runtime_error("部分附件不存在、不属于你或状态异常");
            }
        }

        int64_t newThreadId = db_.threads().create(t, tx.get());
        if (newThreadId == 0) {
            throw std::runtime_error("发帖失败,数据库未返回ID");
        }

        if (!attachmentIds.empty()) {
            int boundCount = db_.attachments().bindToThread(
                newThreadId, userId, attachmentIds, timeutil::now(), tx.get());
            if (boundCount != static_cast<int>(attachmentIds.size())) {
                throw std::runtime_error("附件绑定失败，可能已被其他帖子占用");
            }
        }

        db_.forums().incrThreadCount(forumId, 1, tx.get());

        tx->commit();
        LOG_INFO << "发帖成功: threadId =" << newThreadId << " userId =" << userId;
        return newThreadId;
    } catch (const std::exception& e) {
        tx->rollback();
        LOG_ERROR << "发帖异常回滚: userId =" << userId << " error =" << e.what();
        throw;
    }
}

std::vector<ThreadItemDTO> ThreadService::listLikedThreads(
    int64_t targetUserId, int64_t viewerId, std::optional<Cursor> cursor, int limit) 
{
    LOG_INFO << "查询点赞列表: targetUserId =" << targetUserId << " viewerId =" << viewerId;
    auto items = db_.threads().listLikedByUser(targetUserId, cursor.value(), limit);
    return buildDTOs(items, viewerId);
}

std::vector<ThreadItemDTO> ThreadService::listFavoritedThreads(
    int64_t targetUserId, int64_t viewerId, std::optional<Cursor> cursor, int limit) 
{
    LOG_INFO << "查询收藏列表: targetUserId=" << targetUserId << ", viewerId=" << viewerId;
    auto items = db_.threads().listFavoritedByUser(targetUserId, cursor.value(), limit);
    return buildDTOs(items, viewerId);
}

ThreadDetailDTO ThreadService::getThreadDetail(int64_t threadId, int64_t viewerId) {
    LOG_INFO << "查询帖子详情: threadId=" << threadId << ", viewerId=" << viewerId;

    auto threadOpt = db_.threads().findById(threadId);
    if (!threadOpt) throw std::runtime_error("帖子不存在或已被删除");
    Thread thread = threadOpt.value();

    auto attachments = db_.attachments().findByThread(threadId);

    bool isLiked = viewerId > 0 && db_.likes().exists(viewerId, 1, threadId);
    bool isFavorited = viewerId > 0 && db_.favorites().exists(viewerId, threadId);

    ThreadDetailDTO dto;
    dto.id = thread.id;
    dto.title = thread.title;
    dto.content = thread.content;
    dto.likeCount = thread.likeCount;
    dto.replyCount = thread.replyCount;
    dto.isLiked = isLiked;
    dto.isFavorited = isFavorited;
    dto.createdAt = thread.createdAt;
    dto.attachments = attachments;

    if (thread.isAnonymous == 1 || thread.userId == 0) {
        dto.authorId = 0;
        dto.authorName = "匿名同学";
        if (viewerId > 0 && viewerId == thread.userId) {
            dto.authorName = "我（匿名发布）";
        }
    } else {
        dto.authorId = thread.userId;
        dto.authorName = "用户" + std::to_string(thread.userId);
    }

    return dto;
}

std::vector<ThreadItemDTO> ThreadService::buildDTOs(
    const std::vector<ThreadListItem>& items, int64_t viewerId) 
{
    std::vector<ThreadItemDTO> result;
    result.reserve(items.size());

    for (const auto& item : items) {
        ThreadItemDTO dto;
        dto.id          = item.id;
        dto.title       = item.title;
        dto.isAnonymous = item.isAnonymous == 1;
        dto.replyCount  = item.replyCount;
        dto.likeCount   = item.likeCount;
        dto.createdAt   = item.createdAt;
        dto.isLiked     = item.isLiked;
        dto.isFavorited = item.isFavorited;

        if (!item.coverKey.empty()) {
            dto.coverUrl = CDN_BASE_URL + item.coverKey;
        }

        if (item.isAnonymous == 1 || item.userId == 0) {
            dto.authorId = 0;
            dto.authorName = "匿名同学";
            if (viewerId > 0 && viewerId == item.userId) {
                dto.authorName = "我（匿名）";
            }
        } else {
            dto.authorId = item.userId;
            dto.authorName = "用户" + std::to_string(item.userId); // 实际建议在 SQL JOIN 查好
        }

        result.push_back(std::move(dto));
    }
    return result;
}