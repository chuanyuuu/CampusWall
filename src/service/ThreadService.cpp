#include "service/ThreadService.hpp"
#include "common/Logger.hpp"
#include "common/Time.hpp"
#include "models/Reply.hpp"
#include <cstdint>
#include <endian.h>
#include <exception>
#include <limits>
#include <stdexcept>
#include <sys/types.h>

namespace {

Cursor maxCursor() {
    return Cursor{std::numeric_limits<int64_t>::max(),
                  std::numeric_limits<int64_t>::max()};
}

std::string trimText(const std::string& text) {
    const auto begin = text.find_first_not_of(" \t\r\n");
    if (begin == std::string::npos) return {};
    const auto end = text.find_last_not_of(" \t\r\n");
    return text.substr(begin, end - begin + 1);
}

std::string displayAuthor(int64_t userId) {
    return "用户" + std::to_string(userId);
}

std::string makePreview(const std::string& text) {
    constexpr size_t kMaxBytes = 240;
    if (text.size() <= kMaxBytes) return text;
    size_t end = kMaxBytes;
    while (end > 0 && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80) {
        --end;
    }
    return text.substr(0, end) + "…";
}

}  // namespace

std::vector<ThreadItemDTO> ThreadService::listThreads(int64_t forumId,int64_t viewerId, std::optional<Cursor> cursor, int limit){
    LOG_INFO << "查询帖子列表: forumId = " << forumId << " limit = " << limit;

 ThreadListQuery query;
    query.forumId = forumId;
    query.cursor = cursor;
    query.limit = limit;

    auto items = db_.threads().list(query, viewerId);
    return buildDTOs(items, viewerId);
    
}

std::vector<ThreadItemDTO> ThreadService::listUserThreads(int64_t targetUserId,
                                                          int64_t viewerId,
                                                          std::optional<Cursor> cursor,
                                                          int limit) {
    LOG_INFO << "查询用户帖子: targetUserId = " << targetUserId << " viewerId = " << viewerId;
    auto items = db_.threads().listByUser(targetUserId, cursor.value_or(maxCursor()), limit);
    return buildDTOs(items, viewerId);
}

std::vector<ThreadItemDTO> ThreadService::listPublicUserThreads(
    int64_t targetUserId, int64_t viewerId,
    std::optional<Cursor> cursor, int limit) {
    LOG_INFO << "查询用户公开帖子: targetUserId=" << targetUserId << ", viewerId=" << viewerId;
    auto items = db_.threads().listPublicByUser(targetUserId, cursor.value_or(maxCursor()), limit);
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
    if (forumId <= 0)
        throw std::invalid_argument("请选择要发布的版块");
    auto forumOpt = db_.forums().findById(forumId);
    if (!forumOpt || forumOpt->isDeleted)
        throw std::invalid_argument("版块不存在或已被删除");

    if (userId <= 0 && !attachmentIds.empty()) {
        LOG_WARN << "游客发帖被拒绝: 尝试携带附件";
        throw std::runtime_error("游客无法上传图片/附件，请登录后再试");
    }

    int userRole = 0;
    if (userId > 0) {
        auto userOpt = db_.users().findById(userId);
        if (!userOpt)
            throw std::runtime_error("用户不存在，请重新登录");
        userRole = userOpt->role;
    }
    if (userRole < forumOpt->postRoleMin) {
        if (forumOpt->postRoleMin >= 2)
            throw std::runtime_error("该版块仅管理员可发帖");
        throw std::runtime_error("当前账号没有权限在该版块发帖");
    }

    Thread t;
    t.forumId   = forumId;
    t.userId    = userId;
    t.title     = title;
    t.content   = content;
    t.createdAt = timeutil::now();
    t.updatedAt = t.createdAt;          
    // 游客帖子强制匿名，登录用户按自己的选择。
    t.isAnonymous = (userId <= 0) ? 1 : (requestIsAnonymous ? 1 : 0);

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
    auto items = db_.threads().listLikedByUser(targetUserId, cursor.value_or(maxCursor()), limit);
    auto result = buildDTOs(items, viewerId);
    if (viewerId > 0 && viewerId == targetUserId) {
        for (auto& item : result) item.isLiked = true;
    }
    return result;
}

std::vector<ThreadItemDTO> ThreadService::listFavoritedThreads(
    int64_t targetUserId, int64_t viewerId, std::optional<Cursor> cursor, int limit) 
{
    LOG_INFO << "查询收藏列表: targetUserId=" << targetUserId << ", viewerId=" << viewerId;
    auto items = db_.threads().listFavoritedByUser(targetUserId, cursor.value_or(maxCursor()), limit);
    auto result = buildDTOs(items, viewerId);
    if (viewerId > 0 && viewerId == targetUserId) {
        for (auto& item : result) item.isFavorited = true;
    }
    return result;
}

ThreadDetailDTO ThreadService::getThreadDetail(int64_t threadId, int64_t viewerId, int viewerRole) {
    LOG_INFO << "查询帖子详情: threadId=" << threadId << ", viewerId=" << viewerId;

    auto threadOpt = db_.threads().findById(threadId);
    if (!threadOpt) throw std::runtime_error("帖子不存在或已被删除");
    Thread thread = threadOpt.value();

    auto attachments = db_.attachments().findByThread(threadId);

    bool isLiked = viewerId > 0 && db_.likes().exists(viewerId, 1, threadId);
    bool isFavorited = viewerId > 0 && db_.favorites().exists(viewerId, threadId);

    ThreadDetailDTO dto;
    dto.id = thread.id;
    dto.forumId = thread.forumId;
    dto.title = thread.title;
    dto.content = thread.content;
    dto.likeCount = thread.likeCount;
    dto.replyCount = thread.replyCount;
    dto.favoriteCount = thread.favoriteCount;
    dto.isLiked = isLiked;
    dto.isFavorited = isFavorited;
    dto.createdAt = thread.createdAt;
    dto.isAnonymous = thread.isAnonymous == 1;
    dto.attachments = attachments;

    if (thread.isAnonymous == 1 || thread.userId == 0) {
        dto.authorId = 0;
        dto.authorName = "匿名同学";
        if (viewerId > 0 && viewerId == thread.userId) {
            dto.authorName = "我（匿名发布）";
        }
    } else {
        dto.authorId = thread.userId;
        dto.authorName = displayAuthor(thread.userId);
        auto author = db_.users().findById(thread.userId);
        if (author && !author->username.empty()) {
            dto.authorName = author->username;
        }
        if (author && author->role >= 2) {
            dto.isAdminAuthor = true;
        }
        if (author && !author->avatarKey.empty()) {
            dto.authorAvatarUrl = "/files/" + author->avatarKey;
        }
    }

    dto.canDelete = viewerId > 0 && (viewerRole >= 2 || thread.userId == viewerId);
    return dto;
}

LikeToggleResult ThreadService::toggleLike(int64_t userId, int64_t threadId) {
    if (userId <= 0) throw std::runtime_error("请先登录后再点赞");
    auto threadOpt = db_.threads().findById(threadId);
    if (!threadOpt) throw std::runtime_error("帖子不存在或已被删除");

    bool wasLiked = db_.likes().exists(userId, 1, threadId);
    auto tx = db_.beginTransaction();
    try {
        bool changed = wasLiked
            ? db_.likes().remove(userId, 1, threadId)
            : db_.likes().add(userId, 1, threadId, timeutil::now());
        if (changed) {
            db_.threads().incrLikeCount(threadId, wasLiked ? -1 : 1, tx.get());
        }
        tx->commit();
    } catch (...) {
        tx->rollback();
        throw;
    }

    LikeToggleResult result;
    result.liked = !wasLiked;
    result.likeCount = db_.likes().countByTarget(1, threadId);
    LOG_INFO << "点赞切换: userId=" << userId << " threadId=" << threadId
             << " liked=" << result.liked << " count=" << result.likeCount;
    return result;
}

FavoriteToggleResult ThreadService::toggleFavorite(int64_t userId, int64_t threadId) {
    if (userId <= 0) throw std::runtime_error("请先登录后再收藏");
    auto threadOpt = db_.threads().findById(threadId);
    if (!threadOpt) throw std::runtime_error("帖子不存在或已被删除");

    bool wasFavorited = db_.favorites().exists(userId, threadId);
    auto tx = db_.beginTransaction();
    try {
        bool changed = wasFavorited
            ? db_.favorites().remove(userId, threadId)
            : db_.favorites().add(userId, threadId, timeutil::now());
        if (changed) {
            db_.threads().incrFavoriteCount(threadId, wasFavorited ? -1 : 1, tx.get());
        }
        tx->commit();
    } catch (...) {
        tx->rollback();
        throw;
    }

    FavoriteToggleResult result;
    result.favorited = !wasFavorited;
    result.favoriteCount = db_.favorites().countByThread(threadId);
    LOG_INFO << "收藏切换: userId=" << userId << " threadId=" << threadId
             << " favorited=" << result.favorited << " count=" << result.favoriteCount;
    return result;
}

std::vector<ReplyItemDTO> ThreadService::listReplies(int64_t threadId,
                                                     int64_t viewerId,
                                                     std::optional<Cursor> cursor,
                                                     int limit,
                                                     int viewerRole) {
    auto threadOpt = db_.threads().findById(threadId);
    if (!threadOpt) throw std::runtime_error("帖子不存在或已被删除");

    Cursor start = cursor.value_or(Cursor{0, 0});
    auto items = db_.replies().listByThread(threadId, start, limit);

    std::vector<ReplyItemDTO> result;
    result.reserve(items.size());
    for (const auto& item : items) {
        ReplyItemDTO dto;
        dto.id = item.id;
        dto.userId = item.isAnonymous ? 0 : item.userId;
        dto.isAnonymous = item.isAnonymous != 0;
        // Permission is checked against the real reply author, even when the reply is anonymous.
        dto.canDelete = viewerId > 0 &&
                        (viewerRole >= 2 || viewerId == threadOpt->userId || viewerId == item.userId);
        dto.parentReplyId = item.parentReplyId;
        dto.content = item.content;
        dto.createdAt = item.createdAt;
        if (item.isAnonymous) {
            dto.authorName = (viewerId > 0 && viewerId == item.userId)
                ? "我（匿名）" : "匿名同学";
        } else {
            dto.authorName = item.username.empty() ? displayAuthor(item.userId) : item.username;
            if (!item.avatarKey.empty()) dto.authorAvatarUrl = "/files/" + item.avatarKey;
        }
        result.push_back(std::move(dto));
    }
    return result;
}

int64_t ThreadService::createReply(int64_t userId, int64_t threadId,  const std::string& content,  bool isAnonymous, std::optional<int64_t> parentReplyId) {
    if (userId <= 0) throw std::runtime_error("请先登录后再评论");
    auto threadOpt = db_.threads().findById(threadId);
    if (!threadOpt) throw std::runtime_error("帖子不存在或已被删除");

    std::string text = trimText(content);
    if (text.empty()) throw std::invalid_argument("评论内容不能为空");
    if (text.size() > 2000) throw std::invalid_argument("评论内容不能超过2000字");

    if (parentReplyId.has_value()) {
        auto parent = db_.replies().findById(*parentReplyId);
        if (!parent || parent->threadId != threadId) {
            throw std::invalid_argument("要回复的评论不存在");
        }
    }

    Reply reply;
    reply.threadId = threadId;
    reply.userId = userId;
    reply.parentReplyId = parentReplyId;
    reply.content = text;
    reply.isAnonymous = isAnonymous ? 1 : 0;
    reply.createdAt = timeutil::now();

    auto tx = db_.beginTransaction();
    try {
        int64_t replyId = db_.replies().create(reply, tx.get());
        if (replyId == 0) throw std::runtime_error("评论失败");
        db_.threads().incrReplyCount(threadId, 1, reply.createdAt, tx.get());
        tx->commit();
        LOG_INFO << "评论成功: replyId=" << replyId << " threadId=" << threadId
                 << " userId=" << userId;
        return replyId;
    } catch (...) {
        tx->rollback();
        throw;
    }
}


ReplyDeleteResult ThreadService::deleteReply(int64_t operatorId, int operatorRole, int64_t replyId) {
    if (operatorId <= 0) throw std::runtime_error("请先登录后再删除评论");
    if (replyId <= 0) throw std::invalid_argument("评论不存在或已被删除");
    auto replyOpt = db_.replies().findById(replyId);
    if (!replyOpt) throw std::runtime_error("评论不存在或已被删除");
    const Reply reply = *replyOpt;
    auto threadOpt = db_.threads().findById(reply.threadId);
    if (!threadOpt) throw std::runtime_error("帖子不存在或已被删除");

    const bool isAdmin = operatorRole >= 2;
    const bool isThreadOwner = threadOpt->userId == operatorId;
    const bool isAuthor = reply.userId == operatorId;
    if (!isAdmin && !isThreadOwner && !isAuthor) {
        throw std::runtime_error("没有权限删除该评论");
    }

    auto tx = db_.beginTransaction();
    try {
        if (!db_.replies().softDelete(replyId, tx.get())) {
            throw std::runtime_error("评论不存在或已被删除");
        }
        // Keep only this reply deleted: its children move up to the deleted reply's parent
        // (or become root comments when a root reply is removed).
        db_.replies().reparentChildren(replyId, reply.parentReplyId, tx.get());
        if (!db_.threads().incrReplyCount(reply.threadId, -1, timeutil::now(), tx.get())) {
            throw std::runtime_error("删除评论失败，请稍后重试");
        }
        tx->commit();
        auto updatedThread = db_.threads().findById(reply.threadId);
        ReplyDeleteResult result;
        result.replyId = replyId;
        result.threadId = reply.threadId;
        result.replyCount = updatedThread ? updatedThread->replyCount : 0;
        LOG_INFO << "评论删除成功: replyId=" << replyId
                 << ", threadId=" << reply.threadId
                 << ", operatorId=" << operatorId;
        return result;
    } catch (...) {
        tx->rollback();
        throw;
    }
}

bool ThreadService::deleteThread(int64_t operatorId,int operatorRole, int64_t threadId){
    if (operatorId <= 0) throw std::runtime_error("请先登录后再删除帖子");
    auto thread = db_.threads().findById(threadId);
    if (!thread.has_value()) throw std::runtime_error("帖子不存在或已被删除");
    // 作者可删除自己的帖子；管理员（role >= 2）可删除任意帖子
    if (operatorRole < 2 && thread->userId != operatorId) throw std::runtime_error("没有权限删除该帖子");
    auto tx = db_.beginTransaction();
    try {
        auto now = timeutil::now();
        bool ok = db_.threads().softDelete(threadId, now,tx.get());
        if (!ok) throw std::runtime_error("删帖失败");
        db_.attachments().softDeleteByThread(threadId, now,tx.get());
        db_.replies().softDeleteByThread(threadId, tx.get());
        db_.forums().incrThreadCount(thread->forumId, -1,tx.get());
        tx->commit();
        LOG_INFO << "帖子删除成功: threadId=" << threadId
                 << ", operatorId=" << operatorId;
        return true;
    }catch(...){
        tx->rollback();
        throw;
    }
}

std::vector<ThreadItemDTO> ThreadService::buildDTOs(
    const std::vector<ThreadListItem>& items, int64_t viewerId) 
{
    std::vector<ThreadItemDTO> result;
    result.reserve(items.size());

    for (const auto& item : items) {
        ThreadItemDTO dto;
        dto.id          = item.id;
        dto.forumId     = item.forumId;
        dto.title       = item.title;
        dto.contentPreview = "";
        auto threadOpt = db_.threads().findById(item.id);
        if (threadOpt) {
            dto.contentPreview = makePreview(threadOpt->content);
        }
        dto.isAnonymous = item.isAnonymous == 1;
        dto.replyCount  = item.replyCount;
        dto.likeCount   = item.likeCount;
        dto.createdAt   = item.createdAt;

        bool isLiked = item.isLiked;
        bool isFavorited = item.isFavorited;
        if (viewerId > 0) {
            if (!isLiked) isLiked = db_.likes().exists(viewerId, 1, item.id);
            if (!isFavorited) isFavorited = db_.favorites().exists(viewerId, item.id);
        }
        dto.isLiked     = isLiked;
        dto.isFavorited = isFavorited;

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
            dto.authorName = displayAuthor(item.userId);
            auto author = db_.users().findById(item.userId);
            if (author && !author->username.empty()) {
                dto.authorName = author->username;
            }
            if (author && author->role >= 2) {
                dto.isAdminAuthor = true;
            }
            if (author && !author->avatarKey.empty()) {
                dto.authorAvatarUrl = "/files/" + author->avatarKey;
            }
        }

        result.push_back(std::move(dto));
    }
    return result;
}