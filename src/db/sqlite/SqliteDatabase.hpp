#pragma once

#include <memory>
#include <string>
#include <sqlite3.h>

#include "db/IDatabase.hpp"
#include "repo/sqlite/SqliteUserRepository.hpp"
#include "repo/sqlite/SqliteForumRepository.hpp"
#include "repo/sqlite/SqliteThreadRepository.hpp"
#include "repo/sqlite/SqliteReplyRepository.hpp"
#include "repo/sqlite/SqliteAttachmentRepository.hpp"
#include "repo/sqlite/SqliteLikeRepository.hpp"
#include "repo/sqlite/SqliteFavoriteRepository.hpp"
#include "repo/sqlite/SqliteRefreshTokenRepository.hpp"
#include "repo/sqlite/SqliteEmailVerificationRepository.hpp"
#include "repo/sqlite/SqliteMessagingRepository.hpp"

class SqliteDatabase : public IDatabase {
    public:
        explicit SqliteDatabase(const std::string& dbPath);
        ~SqliteDatabase() override;

        SqliteDatabase(const SqliteDatabase&) = delete;
        SqliteDatabase& operator=(const SqliteDatabase&) = delete;

        std::unique_ptr<ITransaction> beginTransaction() override;

        IUserRepository&         users()         override { return *users_; }
        IForumRepository&        forums()        override { return *forums_; }
        IThreadRepository&       threads()       override { return *threads_; }
        IReplyRepository&        replies()       override { return *replies_; }
        IAttachmentRepository&   attachments()   override { return *attachments_; }
        ILikeRepository&         likes()         override { return *likes_; }
        IFavoriteRepository&     favorites()     override { return *favorites_; }
        IRefreshTokenRepository& refreshTokens() override { return *refreshTokens_; }
        IEmailVerificationRepository& emailCodes() override { return *emailCodes_; }
        IMessagingRepository&    messaging()     override { return *messaging_; }

    private:
        void initPragmas();

        sqlite3* conn_ = nullptr;

        std::unique_ptr<SqliteUserRepository>         users_;
        std::unique_ptr<SqliteForumRepository>        forums_;
        std::unique_ptr<SqliteThreadRepository>       threads_;
        std::unique_ptr<SqliteReplyRepository>        replies_;
        std::unique_ptr<SqliteAttachmentRepository>   attachments_;
        std::unique_ptr<SqliteLikeRepository>         likes_;
        std::unique_ptr<SqliteFavoriteRepository>     favorites_;
        std::unique_ptr<SqliteRefreshTokenRepository> refreshTokens_;
        std::unique_ptr<SqliteEmailVerificationRepository> emailCodes_;
        std::unique_ptr<SqliteMessagingRepository>    messaging_;
};