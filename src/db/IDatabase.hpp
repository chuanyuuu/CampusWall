#pragma once

#include <memory>
#include "ITransaction.hpp"
#include "repo/IAttachmentRepository.hpp"
#include "repo/IUserRepository.hpp"
#include "repo/IMessagingRepository.hpp"
#include "repo/IFavoriteRepository.hpp"
#include "repo/ILikeRepository.hpp"
#include "repo/IForumRepository.hpp"
#include "repo/IRefreshTokenRepository.hpp"
#include "repo/IEmailVerificationRepository.hpp"
#include "repo/IReplyRepository.hpp"
#include "repo/IThreadRepository.hpp"
#include "repo/IUserRepository.hpp"


class IDatabase
{
    public:
        virtual ~IDatabase() = default;

        virtual std::unique_ptr<ITransaction> beginTransaction() = 0;

        virtual IAttachmentRepository& attachments() = 0;
        virtual IUserRepository& users() = 0;
        virtual IFavoriteRepository& favorites() = 0;
        virtual ILikeRepository& likes() = 0;
        virtual IForumRepository& forums() = 0;
        virtual IRefreshTokenRepository& refreshTokens() = 0;
        virtual IEmailVerificationRepository& emailCodes() = 0;
        virtual IReplyRepository& replies() = 0;
        virtual IThreadRepository& threads() = 0;
        virtual IMessagingRepository& messaging() = 0;
};