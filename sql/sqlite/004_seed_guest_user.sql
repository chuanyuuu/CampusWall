-- ============================================================
-- 系统保留的游客账号（id = 0）
-- 仅用于给游客帖子提供合法的 user_id 外键；该账号不能登录。
-- 游客帖子在业务层强制匿名展示（authorName = 匿名同学）。
-- ============================================================

INSERT OR IGNORE INTO users(id, username, password_hash, salt, email, avatar_key,
                           role, status, used_bytes, created_at, updated_at)
VALUES (0, '__guest__', '!', '!', '__guest__@campuswall.local', NULL,
        0, 2, 0, strftime('%s','now'), strftime('%s','now'));
