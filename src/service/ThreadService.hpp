#pragma once

#include <string>
#include <vector>
#include <cstdint>
#include <optional>
#include "db/IDatabase.hpp"
#include "models/Cursor.hpp"
#include "repo/IThreadRepository.hpp"


struct ThreadItemDTO {
    int64_t id;
    int64_t authorId;        
    std::string authorName; 
    std::string title;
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
    int64_t authorId;
    std::string authorName;
    std::string title;
    std::string content;    
    bool isAnonymous;
    int64_t likeCount;
    int64_t replyCount;
    bool isLiked;
    bool isFavorited;
    int64_t createdAt;
    
    std::vector<struct Attachment> attachments;
};

class ThreadService {
    public:
        explicit ThreadService(IDatabase& db,const std::string& url) :  db_(db) , CDN_BASE_URL(url){}

        std::vector<ThreadItemDTO> listThreads(int64_t forumId, 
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

    ThreadDetailDTO getThreadDetail(int64_t threadId, int64_t viewerId);
    private:
        IDatabase &db_;
        const std::string& CDN_BASE_URL;
        std::vector<ThreadItemDTO> buildDTOs(const std::vector<ThreadListItem>& items, int64_t viewerId);
};