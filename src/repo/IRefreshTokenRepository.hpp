#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "models/RefreshToken.hpp"
#include "db/ITransaction.hpp"


class IRefreshTokenRepository {
    public:
        virtual ~IRefreshTokenRepository() = default;

        // ---- 写 ----

        /** 插入一条 refresh token 记录（存哈希），返回自增 id */
        virtual int64_t create(const RefreshToken& rt,
                            ITransaction* tx = nullptr) = 0;

        /** 按哈希撤销单条：UPDATE revoked=1 WHERE token_hash=? AND revoked=0 */
        virtual bool revoke(const std::string& tokenHash,
                            ITransaction* tx = nullptr) = 0;

        /** 撤销某用户全部未撤销记录（改密码、封号、重用检测） */
        virtual int revokeAllByUser(int64_t userId,
                                    ITransaction* tx = nullptr) = 0;

        /** 物理删除已过期的记录（定时清理用） */
        virtual int deleteExpired(int64_t beforeTs) = 0;

        // ---- 读 ----

        /** 按哈希查记录（验证 refresh token 时用） */
        virtual std::optional<RefreshToken> findByHash(
            const std::string& tokenHash) = 0;

        /** 查某用户所有未撤销且未过期的记录（设备管理用，可选） */
        virtual std::vector<RefreshToken> listActiveByUser(int64_t userId) = 0;
};