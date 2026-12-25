-- ============================================================
-- 注册邮箱验证码（同一邮箱同一用途仅保留最新一条）
-- ============================================================
CREATE TABLE IF NOT EXISTS email_verification_codes (
  id          INTEGER PRIMARY KEY AUTOINCREMENT,
  email       TEXT    NOT NULL,
  purpose     TEXT    NOT NULL DEFAULT 'register',
  code_hash   TEXT    NOT NULL,
  attempts    INTEGER NOT NULL DEFAULT 0,
  expires_at  INTEGER NOT NULL,
  used        INTEGER NOT NULL DEFAULT 0,
  created_at  INTEGER NOT NULL,
  UNIQUE (email, purpose)
);

CREATE INDEX IF NOT EXISTS idx_email_codes_expiry
  ON email_verification_codes(expires_at);
