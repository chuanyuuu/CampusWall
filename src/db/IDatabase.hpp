#pragma once

#include <memory>
#include "ITransaction.hpp"
#include "IAttachmentRepository.hpp"
#include "IUserRepository.hpp"
#include "IFavoriteRepository.hpp"
#include "ILikeRepository.hpp"
#include "IForumRepository.hpp"
#include "IRefreshTokenRepository.hpp"
#include "IReplyRepository.hpp"
#include "IThreadRepository.hpp"
#include "IUserRepository.hpp"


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
        virtual IReplyRepository& replies() = 0;
        virtual IThreadRepository& threads() = 0;
};