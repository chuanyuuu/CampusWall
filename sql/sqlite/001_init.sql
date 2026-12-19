-- ============================================================
-- 校园墙 SQLite 建表脚本
-- 执行：sqlite3 campus.db < sql/sqlite/001_init.sql
-- ============================================================

PRAGMA foreign_keys = ON;
PRAGMA journal_mode = WAL;
PRAGMA synchronous = NORMAL;

-- ------------------------------------------------------------
-- 用户
-- role: 0=普通用户 1=版主 2=管理员
-- ------------------------------------------------------------
CREATE TABLE IF NOT EXISTS users (
  id            INTEGER PRIMARY KEY AUTOINCREMENT,
  username      TEXT    NOT NULL UNIQUE,
  password_hash TEXT    NOT NULL,
  salt          TEXT    NOT NULL,
  email         TEXT    NOT NULL UNIQUE,
  avatar_key    TEXT,
  role          INTEGER NOT NULL DEFAULT 0,
  status        INTEGER NOT NULL DEFAULT 0,   -- 0正常 1禁言 2封号
  used_bytes    INTEGER NOT NULL DEFAULT 0,   -- 冗余：已用存储
  created_at    INTEGER NOT NULL,
  updated_at    INTEGER NOT NULL
);

-- ------------------------------------------------------------
-- 版块（无子板块，平铺）
-- post_role_min: 发帖最低角色，0=所有人 2=仅管理员
-- ------------------------------------------------------------
CREATE TABLE IF NOT EXISTS forums (
  id            INTEGER PRIMARY KEY AUTOINCREMENT,
  name          TEXT    NOT NULL UNIQUE,
  description   TEXT,
  sort_order    INTEGER NOT NULL DEFAULT 0,
  post_role_min INTEGER NOT NULL DEFAULT 0,
  thread_count  INTEGER NOT NULL DEFAULT 0,
  post_count    INTEGER NOT NULL DEFAULT 0,
  is_deleted    INTEGER NOT NULL DEFAULT 0,
  created_at    INTEGER NOT NULL,
  updated_at    INTEGER NOT NULL
);

-- ------------------------------------------------------------
-- 主题（帖子）
-- is_official / is_pinned: 管理员官方帖、置顶帖
-- content 里存 attachment:id 占位，不存 URL
-- ------------------------------------------------------------
CREATE TABLE IF NOT EXISTS threads (
  id             INTEGER PRIMARY KEY AUTOINCREMENT,
  forum_id       INTEGER NOT NULL,
  user_id        INTEGER NOT NULL,
  title          TEXT    NOT NULL,
  content        TEXT    NOT NULL,
  is_anonymous   INTEGER NOT NULL DEFAULT 0,
  is_official    INTEGER NOT NULL DEFAULT 0,
  is_pinned      INTEGER NOT NULL DEFAULT 0,
  views          INTEGER NOT NULL DEFAULT 0,
  reply_count    INTEGER NOT NULL DEFAULT 0,
  like_count     INTEGER NOT NULL DEFAULT 0,
  favorite_count INTEGER NOT NULL DEFAULT 0,
  is_deleted     INTEGER NOT NULL DEFAULT 0,
  created_at     INTEGER NOT NULL,
  updated_at     INTEGER NOT NULL,
  FOREIGN KEY (forum_id) REFERENCES forums(id),
  FOREIGN KEY (user_id)  REFERENCES users(id)
);

-- ------------------------------------------------------------
-- 回复（评论）
-- parent_reply_id: 楼中楼，NULL=直接回复主题
-- ------------------------------------------------------------
CREATE TABLE IF NOT EXISTS replies (
  id              INTEGER PRIMARY KEY AUTOINCREMENT,
  thread_id       INTEGER NOT NULL,
  user_id         INTEGER NOT NULL,
  parent_reply_id INTEGER,
  content         TEXT    NOT NULL,
  is_anonymous    INTEGER NOT NULL DEFAULT 0,
  is_deleted      INTEGER NOT NULL DEFAULT 0,
  created_at      INTEGER NOT NULL,
  FOREIGN KEY (thread_id)       REFERENCES threads(id),
  FOREIGN KEY (user_id)         REFERENCES users(id),
  FOREIGN KEY (parent_reply_id) REFERENCES replies(id)
);

-- ------------------------------------------------------------
-- 点赞（多态：target_type 1=帖子 2=评论）
-- UNIQUE 防重复点赞
-- ------------------------------------------------------------
CREATE TABLE IF NOT EXISTS likes (
  id          INTEGER PRIMARY KEY AUTOINCREMENT,
  user_id     INTEGER NOT NULL,
  target_type INTEGER NOT NULL,
  target_id   INTEGER NOT NULL,
  created_at  INTEGER NOT NULL,
  UNIQUE (user_id, target_type, target_id),
  FOREIGN KEY (user_id) REFERENCES users(id)
);

-- ------------------------------------------------------------
-- 收藏（只收藏帖子）
-- ------------------------------------------------------------
CREATE TABLE IF NOT EXISTS favorites (
  id         INTEGER PRIMARY KEY AUTOINCREMENT,
  user_id    INTEGER NOT NULL,
  thread_id  INTEGER NOT NULL,
  created_at INTEGER NOT NULL,
  UNIQUE (user_id, thread_id),
  FOREIGN KEY (user_id)   REFERENCES users(id),
  FOREIGN KEY (thread_id) REFERENCES threads(id)
);

-- ------------------------------------------------------------
-- 附件元数据（文件本体在 MinIO）
-- status: 0上传中 1就绪 2已绑定 3失败
-- thread_id/reply_id 二选一，NULL=未绑定（孤儿）
-- storage_key: MinIO objectKey，如 2026/12/uuid.jpg
-- ------------------------------------------------------------
CREATE TABLE IF NOT EXISTS attachments (
  id            INTEGER PRIMARY KEY AUTOINCREMENT,
  user_id       INTEGER NOT NULL,
  thread_id     INTEGER,
  reply_id      INTEGER,
  real_filename TEXT    NOT NULL,
  storage_key   TEXT    NOT NULL UNIQUE,
  mime_type     TEXT    NOT NULL,
  file_size     INTEGER NOT NULL,
  sha256        TEXT,
  width         INTEGER,
  height        INTEGER,
  duration_ms   INTEGER,
  poster_key    TEXT,
  status        INTEGER NOT NULL DEFAULT 0,
  is_deleted    INTEGER NOT NULL DEFAULT 0,
  created_at    INTEGER NOT NULL,
  updated_at    INTEGER NOT NULL,
  CHECK (thread_id IS NULL OR reply_id IS NULL),
  FOREIGN KEY (user_id)   REFERENCES users(id),
  FOREIGN KEY (thread_id) REFERENCES threads(id),
  FOREIGN KEY (reply_id)  REFERENCES replies(id)
);

-- ------------------------------------------------------------
-- Refresh Token（存哈希，可撤销，支持多设备）
-- ------------------------------------------------------------
CREATE TABLE IF NOT EXISTS refresh_tokens (
  id          INTEGER PRIMARY KEY AUTOINCREMENT,
  user_id     INTEGER NOT NULL,
  token_hash  TEXT    NOT NULL UNIQUE,
  device_info TEXT,
  expires_at  INTEGER NOT NULL,
  revoked     INTEGER NOT NULL DEFAULT 0,
  created_at  INTEGER NOT NULL,
  FOREIGN KEY (user_id) REFERENCES users(id)
  UNIQUE(user_id)
);

-- ------------------------------------------------------------
-- 举报（校园墙必备）
-- target_type: 1=帖子 2=评论 3=用户
-- status: 0待处理 1已处理 2驳回
-- ------------------------------------------------------------
CREATE TABLE IF NOT EXISTS reports (
  id          INTEGER PRIMARY KEY AUTOINCREMENT,
  reporter_id INTEGER NOT NULL,
  target_type INTEGER NOT NULL,
  target_id   INTEGER NOT NULL,
  reason      TEXT    NOT NULL,
  status      INTEGER NOT NULL DEFAULT 0,
  handled_by  INTEGER,
  created_at  INTEGER NOT NULL,
  handled_at  INTEGER,
  FOREIGN KEY (reporter_id) REFERENCES users(id),
  FOREIGN KEY (handled_by)  REFERENCES users(id)
);