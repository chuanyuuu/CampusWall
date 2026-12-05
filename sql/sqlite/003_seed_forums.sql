-- ============================================================
-- 预置默认版块（migration 时执行一次）
-- ============================================================

INSERT OR IGNORE INTO forums(name, description, sort_order, post_role_min,
                             thread_count, post_count, is_deleted,
                             created_at, updated_at)
VALUES
  ('校园动态', '校园新闻、活动通知',       10, 0, 0, 0, 0,
   strftime('%s','now'), strftime('%s','now')),
  ('浔高瓦友墙', '无畏契约',         20, 0, 0, 0, 0,
   strftime('%s','now'), strftime('%s','now')),
  ('浔高GO友墙', 'CSGO',             30, 0, 0, 0, 0,
   strftime('%s','now'), strftime('%s','now')),
  ('公告区',   '官方公告，仅管理员可发帖', 0, 2, 0, 0, 0,
   strftime('%s','now'), strftime('%s','now'));