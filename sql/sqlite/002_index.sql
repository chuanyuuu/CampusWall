-- ============================================================
-- 索引：覆盖高频查询
-- ============================================================

-- 用户
CREATE INDEX IF NOT EXISTS idx_users_username ON users(username);

-- 版块：列表按 sort_order 排
CREATE INDEX IF NOT EXISTS idx_forums_order
  ON forums(sort_order, id) WHERE is_deleted = 0;

-- 帖子列表：按版块 + 置顶优先 + 时间倒序
CREATE INDEX IF NOT EXISTS idx_threads_forum_list
  ON threads(forum_id, is_pinned DESC, created_at DESC, id DESC)
  WHERE is_deleted = 0;

-- 个人主页：我发布的
CREATE INDEX IF NOT EXISTS idx_threads_user_list
  ON threads(user_id, created_at DESC, id DESC)
  WHERE is_deleted = 0;

-- 回复列表
CREATE INDEX IF NOT EXISTS idx_replies_thread
  ON replies(thread_id, is_deleted, created_at ASC, id ASC);

-- 楼中楼
CREATE INDEX IF NOT EXISTS idx_replies_parent
  ON replies(parent_reply_id) WHERE parent_reply_id IS NOT NULL;

-- 点赞：按目标查 + 按用户查
CREATE INDEX IF NOT EXISTS idx_likes_target
  ON likes(target_type, target_id);
CREATE INDEX IF NOT EXISTS idx_likes_user
  ON likes(user_id, target_type, created_at DESC);

-- 收藏
CREATE INDEX IF NOT EXISTS idx_fav_user
  ON favorites(user_id, created_at DESC, id DESC);
CREATE INDEX IF NOT EXISTS idx_fav_thread
  ON favorites(thread_id);

-- 附件：发帖时校验归属（findForBind）
CREATE INDEX IF NOT EXISTS idx_att_user_unbound
  ON attachments(user_id, thread_id)
  WHERE thread_id IS NULL AND is_deleted = 0;

-- 附件：详情页查某帖所有附件
CREATE INDEX IF NOT EXISTS idx_att_thread
  ON attachments(thread_id, status)
  WHERE thread_id IS NOT NULL AND is_deleted = 0;

-- 附件：回复附件
CREATE INDEX IF NOT EXISTS idx_att_reply
  ON attachments(reply_id)
  WHERE reply_id IS NOT NULL AND is_deleted = 0;

-- 附件：孤儿清理
CREATE INDEX IF NOT EXISTS idx_att_orphan
  ON attachments(created_at)
  WHERE thread_id IS NULL AND reply_id IS NULL AND is_deleted = 0;

-- 附件：秒传查重
CREATE INDEX IF NOT EXISTS idx_att_sha256
  ON attachments(sha256) WHERE sha256 IS NOT NULL;

-- Refresh Token：按用户查
CREATE INDEX IF NOT EXISTS idx_rt_user
  ON refresh_tokens(user_id, revoked);

-- 举报：待处理列表
CREATE INDEX IF NOT EXISTS idx_reports_pending
  ON reports(status, created_at ASC) WHERE status = 0;