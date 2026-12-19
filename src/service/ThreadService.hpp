#pragma once

#include <string>
#include <vector>
#include <cstdint>
#include <optional>
#include "db/IDatabase.hpp"
#include "models/Cursor.hpp"


struct ThreadItemDTO {
    int64_t id;
    int64_t forumId = 0;
    int64_t authorId;        
    std::string authorName; 
    std::string title;
    std::string contentPreview;
    bool isAnonymous;
    int64_t replyCount;
    int64_t likeCount;
    bool isLiked;           
    bool isFavorited;       
    std::string coverUrl;  
    int64_t createdAt;
};

struct ThreadDetailDTO {
    int64_t id;
    int64_t forumId = 0;
    int64_t authorId;
    std::string authorName;
    std::string title;
    std::string content;    
    bool isAnonymous;
    int64_t likeCount;
    int64_t replyCount;
    int64_t favoriteCount = 0;
    bool isLiked;
    bool isFavorited;
    int64_t createdAt;
    bool canDelete = false;
    
    std::vector<struct Attachment> attachments;
};

struct ReplyItemDTO {
    int64_t id = 0;
    int64_t userId = 0;
    std::string authorName;
    bool isAnonymous = false;
    std::optional<int64_t> parentReplyId;
    std::string content;
    int64_t createdAt = 0;
};

struct LikeToggleResult {
    bool liked = false;
    int64_t likeCount = 0;
};

struct FavoriteToggleResult {
    bool favorited = false;
    int64_t favoriteCount = 0;
};

class ThreadService {
    public:
        explicit ThreadService(IDatabase& db,const std::string& url) :  db_(db) , CDN_BASE_URL(url){}

        std::vector<ThreadItemDTO> listThreads(int64_t forumId, 
                                           int64_t viewerId,
                                           std::optional<Cursor> cursor, 
                                           int limit);

        std::vector<ThreadItemDTO> listUserThreads(int64_t targetUserId,
                                                   int64_t viewerId,
                                                   std::optional<Cursor> cursor,
                                                   int limit);

        std::vector<ThreadItemDTO> searchThreads(const std::string& keyword, 
                                                int64_t viewerId,
                                                std::optional<Cursor> cursor, 
                                                int limit);

        int64_t createThread(int64_t userId, 
                            int64_t forumId, 
                            const std::string& title, 
                            const std::string& content, 
                            bool requestIsAnonymous,
                            const std::vector<int64_t>& attachmentIds);

        std::vector<ThreadItemDTO> listLikedThreads(int64_t targetUserId, 
                                                    int64_t viewerId,
                                                    std::optional<Cursor> cursor, 
                                                    int limit);

        std::vector<ThreadItemDTO> listFavoritedThreads(int64_t targetUserId, 
                                                        int64_t viewerId,
                                                        std::optional<Cursor> cursor, 
                                                        int limit);

        ThreadDetailDTO getThreadDetail(int64_t threadId, int64_t viewerId, int viewerRole = 0);

        LikeToggleResult toggleLike(int64_t userId, int64_t threadId);

        FavoriteToggleResult toggleFavorite(int64_t userId, int64_t threadId);

        std::vector<ReplyItemDTO> listReplies(int64_t threadId,
                                             int64_t viewerId,
                                             std::optional<Cursor> cursor,
                                             int limit);

        int64_t createReply(int64_t userId,
                            int64_t threadId,
                            const std::string& content,
                            bool isAnonymous,
                            std::optional<int64_t> parentReplyId);

        bool deleteThread(int64_t operatorId,
                          int operatorRole,
                          int64_t threadId
        );

    private:
        IDatabase &db_;
        const std::string& CDN_BASE_URL;
        std::vector<ThreadItemDTO> buildDTOs(const std::vector<ThreadListItem>& items, int64_t viewerId);
};
