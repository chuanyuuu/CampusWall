# CampusWall 技术实现文档

> 面向维护者的逐文件实现说明。对应仓库：`chuanyuuu/CampusWall`，当前分支 `main`。本文以 2026-12-25 的代码状态为准，覆盖后端的认证、版块、帖子、评论、私信、通知、图片上传、个人头像、邮件验证码，以及前端的全部页面/组件/核心模块、SQL 迁移、nginx/MinIO 部署文件。

---

## 1. 系统概览

### 1.1 技术栈

| 层 | 技术 | 说明 |
|---|---|---|
| 语言 | C++20 | 后端全部业务代码 |
| Web 框架 | Drogon | HTTP Controller + WebSocket Controller + 全局 Filter |
| 数据库 | SQLite3 | WAL 模式，启动时自动迁移；默认文件 `campus.db` |
| JSON | JsonCpp | 请求/响应 JSON、邮件模板数据序列化 |
| JWT | cpp-jwt | HS256；access token + refresh token |
| 密码学 | OpenSSL | SHA-256、HMAC-SHA256、`RAND_bytes` |
| 对象存储 | MinIO（S3 兼容） | 图片原文件；bucket `campus-wall` |
| HTTP 客户端 | libcurl | MinIO 请求、链接预览抓取 |
| 邮件 | 腾讯云 SES C++ SDK | `MailSender` 模板邮件 |
| 前端 | Vue 3 ESM + 原生 JavaScript | 无打包步骤；Hash 路由；所有模块通过浏览器原生 ESM 加载 |
| 反向代理 | nginx | 对外 `8080`，反代后端 `8081`、MinIO `/files/`、WebSocket `/ws` |

### 1.2 运行形态

```text
Browser (Vue 3 ESM, www/)
    │  http://host:8080  （推荐；直接访问 127.0.0.1:8081 也可）
    ▼
nginx :8080
    ├── /api/*  ─────────────► Drogon 127.0.0.1:8081
    ├── /ws     ─────────────► Drogon 127.0.0.1:8081（WebSocket Upgrade）
    ├── /files/* ────────────► MinIO 127.0.0.1:9000/campus-wall/*
    └── /       ─────────────► Drogon（提供 www/ 静态前端）
                                 │
                                 ├── SQLite campus.db
                                 ├── MinIO bucket campus-wall
                                 └── 腾讯云 SES（MailSender）
```

- 后端启动入口为根目录 `main.cpp`；systemd 服务 `campuswall.service` 的工作目录为项目根目录，读取根目录 `config/config.json`、`campus.db`、`www/`、`sql/`。
- 浏览器端的 `API_BASE` 默认为当前 origin（空字符串），即通过 nginx 访问时请求 `http://host:8080/api/...`；直接访问 `8081` 时也走相对路径。
- 后端对 `/files/{年}/{月}/{文件}` 也提供只读转发（`AttachmentController::serveFile`），因此即使不经 nginx 直接访问 8081，帖子附件与头像也能显示。

### 1.3 当前功能状态

- 登录/注册、JWT 刷新、退出、图形验证码（登录）、注册邮箱验证码（**当前由配置关闭**）。
- 版块列表/创建/删除，帖子列表/详情/发布/删除、点赞、收藏、搜索、个人主页。
- 评论、楼中楼回复、@提及、标签、Markdown 渲染、链接预览。
- 私信、关注/互关、通知、WebSocket 实时推送、未读数。
- 帖子图片上传（MinIO）、个人头像上传（MinIO）并在全站显示。
- nginx + MinIO + 后端均已配置为 systemd 服务；MinIO bucket 在启动时自动检查/创建并设置公开只读策略。
- `custom_config.auth.requireEmailCode` 当前为 `false`，注册不要求邮箱验证码；相关代码、数据库表均保留，可随时开启。
- 当前环境的 `tencentsdk` 凭据为空，未实际发送腾讯云邮件。

---

## 2. 仓库文件总览

```text
CampusWall/
├── CMakeLists.txt / .gitignore / README.md
├── .vscode/c_cpp_properties.json
├── config/                     本地敏感配置（被 .gitignore 忽略，不在仓库）
├── sql/sqlite/                 001~008 数据库迁移
├── src/
│   ├── main.cpp
│   ├── auth/                   JwtUtil、PasswordHash
│   ├── common/                 Config、Logger、Response、Time、MailSender、MinioClient、ImageUtils
│   ├── controllers/            Auth/Forum/Thread/User/Attachment/Chat/Ws/LinkPreview
│   ├── db/                     IDatabase、事务接口、DatabaseFactory、SQLite 实现/迁移器/语句封装
│   ├── filters/                AuthFilter（全局鉴权过滤器）
│   ├── models/                 领域模型结构体
│   ├── realtime/               RealtimeHub（WebSocket 连接表）
│   ├── repo/                   仓储接口
│   ├── repo/sqlite/            SQLite 仓储实现
│   └── service/                Auth/Forum/Thread/User/Attachment 业务服务
├── www/                        Vue 3 ESM 前端
│   ├── index.html
│   ├── favicon.ico
│   └── assets/{css,js,images}
├── deploy/                     nginx / systemd / MinIO 环境模板与部署说明
├── docs/TECHNICAL_IMPLEMENTATION.md  本文
├── build/                      本机构建产物（忽略）
├── campus.db*                 本地数据库（忽略）
└── uploads/                    旧上传目录（忽略/预留）
```

> 本地 `config/config.json`、`build/`、`campus.db*`、`uploads/` 属于运行数据，被 `.gitignore` 排除，不应提交。仓库中的部署模板不包含真实密钥。

---

## 3. 构建、启动与配置

### 3.1 `CMakeLists.txt`

- C++20（`CMAKE_CXX_STANDARD 20`），未指定构建类型时默认 `Debug`。
- `file(GLOB_RECURSE ... CONFIGURE_DEPENDS src/*.cpp)` 递归收集所有后端源文件，新增 `.cpp` 后构建会自动重新配置。
- `find_package`：`cpp-jwt`、`OpenSSL`、`Drogon`、`CURL`、`Threads`。
- 腾讯云 SDK：`SDK_ROOT` 默认 `/usr/local`；查找 `tencentcloud-sdk-cpp-ses`、`tencentcloud-sdk-cpp-core`，找不到直接 `FATAL_ERROR`；头文件使用 `SYSTEM` 包含（避免第三方警告）。
- 链接 `SQLite3_lib`、`Drogon::Drogon`、`cpp-jwt::cpp-jwt`、OpenSSL、libcurl、Threads、两个 SES 库；设置 `BUILD_RPATH/INSTALL_RPATH=/usr/local/lib`。
- `copy_sql_assets`、`copy_config_assets`、`copy_www_assets` 自定义目标：每次构建把根目录 `sql/`、`config/`、`www/` 复制到 `build/`。
- 编译选项 `-Wall -Wextra`。

### 3.2 启动流程 `src/main.cpp`

1. `drogon::app().loadConfigFile("config/config.json")` 读取 Drogon 配置；
2. `loadConfig()` 读取 `custom_config` 得到 `AppConfig`；
3. `JwtUtil::init(secret, issuer)`；
4. 按 `tencentsdk.secretId/secretKey` 是否齐全决定是否初始化 `MailSender`；缺凭据只打印警告；不阻断启动；
5. `createDatabase(appConfig.db)`：执行 SQLite 迁移并构造 `SqliteDatabase`；
6. 构造 `MinioClient` 调 `ensureBucket()`：创建 bucket、设置公开只读策略；失败只警告；
7. 注册全局 `AuthFilter` 与 8 个控制器：
   - `AuthController(db, auth.requireEmailCode)`
   - `ForumController(db)`
   - `ThreadController(db, minio.baseUrl)`
   - `AttachmentController(db, minio)`
   - `UserController(db, minio)`
   - `LinkPreviewController()`
   - `ChatController(db)`
   - `WsController(db)`
8. `drogon::app().run()`。

### 3.3 配置结构

`src/common/Config.hpp/.cpp` 定义：

| 结构 | 字段 |
|---|---|
| `DbConfig` | `backend`（默认 sqlite）、`sqlitePath`（默认 `campus.db`） |
| `JwtConfig` | `secret`、`issuer`（默认 `campus-wall`） |
| `AuthConfig` | `requireEmailCode`（默认 true；当前配置设为 false） |
| `MinioConfig` | `endpoint`、`accessKey`、`secretKey`、`bucket`、`useHttps`、`baseUrl` |
| `MailConfig`（`campuswall` 命名空间，定义在 `MailSender.h`） | `secretId`、`secretKey`、`region`、`fromEmail`、`replyTo`、`defaultTemplateId` |
| `AppConfig` | 以上五组配置 |

- 所有字段位于 Drogon 的 `custom_config` 下：`db`、`jwt`、`auth`、`minio`、`tencentsdk`。
- JWT secret 为空或占位值会抛异常阻止启动；`region` 为空回退 `ap-hongkong`；`defaultTemplateId` 支持数字或数字字符串。
- 配置开关 `custom_config.auth.requireEmailCode=true/false` 控制注册是否强制邮箱验证码。前端通过公开接口 `GET /api/auth/config` 获取该值。
- **配置样例及字段含义**见根目录 `README.md` 第 4 节。

---

## 4. 数据库与迁移

数据库层位于 `src/db/`、`src/repo/`、`sql/sqlite/`。

### 4.1 迁移文件逐项说明

| 文件 | 作用 |
|---|---|
| `sql/sqlite/001_init.sql` | 基础表：`users`、`forums`、`threads`、`replies`、`likes`、`favorites`、`attachments`、`refresh_tokens`、`reports`；设置外键、WAL、索引等基础结构 |
| `sql/sqlite/002_index.sql` | 高频查询索引：版块排序、帖子列表游标、个人主页、回复、点赞、收藏、附件、refresh token、举报待处理等（含部分索引） |
| `sql/sqlite/003_seed_forums.sql` | 预置版块：校园动态、浔高瓦友墙、浔高GO友墙、公告区（公告区 `post_role_min=2`） |
| `sql/sqlite/004_seed_guest_user.sql` | 系统游客账号 `id=0, username=__guest__`，用于游客帖子的外键；不能登录 |
| `sql/sqlite/005_add_user_bio.sql` | `ALTER TABLE users ADD COLUMN bio TEXT` |
| `sql/sqlite/006_messages_notifications.sql` | `messages`（私信）与 `notifications`（点赞/收藏/评论通知）表及索引 |
| `sql/sqlite/007_follows.sql` | `follows(follower_id, followee_id, created_at)` 关注关系表 |
| `sql/sqlite/008_email_verification_codes.sql` | `email_verification_codes`：`email`、`purpose`、`code_hash`、`attempts`、`expires_at`、`used`、`created_at`；`UNIQUE(email,purpose)` |

迁移顺序定义在 `src/db/DatabaseFactory.cpp::kMigrationFiles`，由 `SqliteMigrator` 按序执行；`schema_migrations` 记录已执行文件，重复启动不会重复执行。迁移中的 `PRAGMA` 由迁移器在事务外处理。

### 4.2 核心表字段

| 表 | 关键字段与约束 |
|---|---|
| `users` | `id` PK；`username` UNIQUE；`password_hash`、`salt`；`email` UNIQUE；`avatar_key`；`role`（0/1/2）；`status`（0 正常/1 禁言/2 封号）；`used_bytes`；时间戳；005 迁移增加 `bio` |
| `forums` | `name` UNIQUE；`description`；`sort_order`；`post_role_min`；`thread_count`/`post_count`；`is_deleted`；时间戳 |
| `threads` | `forum_id`、`user_id` 外键；`title`、`content`；`is_anonymous`、`is_official`、`is_pinned`；`views`、`reply_count`、`like_count`、`favorite_count`；`is_deleted`；时间戳 |
| `replies` | `thread_id`、`user_id`、可空 `parent_reply_id`（楼中楼）；`content`；`is_anonymous`；`is_deleted`；`created_at` |
| `likes` | 多态：`target_type`（1 帖子、2 评论）+ `target_id`；`UNIQUE(user_id,target_type,target_id)` |
| `favorites` | 帖子收藏：`UNIQUE(user_id,thread_id)` |
| `attachments` | `user_id`、可空 `thread_id`/`reply_id`（CHECK 至多一个）；`real_filename`、`storage_key` UNIQUE、`mime_type`、`file_size`、`sha256`、尺寸/时长/封面字段；`status`（0 上传中、1 就绪、2 已绑定、3 失败）；`is_deleted`；时间戳 |
| `refresh_tokens` | `user_id`、`token_hash` UNIQUE、`device_info`、`expires_at`、`revoked`、`created_at`；一个用户一条活动记录（代码用 revoke 重置） |
| `reports` | 举报预留：`reporter_id`、`target_type`、`target_id`、`reason`、`status`、`handled_by`、时间戳 |
| `messages` | `sender_id`、`receiver_id`、`content`、`is_read`、`created_at`；会话/收件索引 |
| `notifications` | `user_id`、`actor_id`、`actor_name`、`type`、`thread_id`、`thread_title`、`content`、`is_read`、`created_at` |
| `follows` | 复合主键 `(follower_id,followee_id)`；`created_at`；`followee_id` 索引 |
| `email_verification_codes` | `email+purpose` 唯一；只存 `SHA-256(purpose:email:code)`；`attempts`、`expires_at`、`used`、`created_at`；过期索引 |

### 4.3 DB 辅助层

| 文件 | 实现 |
|---|---|
| `src/db/IDatabase.hpp` | 纯虚聚合接口：`beginTransaction()`，以及 `users()/forums()/threads()/replies()/attachments()/likes()/favorites()/refreshTokens()/messaging()/emailCodes()` |
| `src/db/DatabaseFactory.hpp/.cpp` | `createDatabase(DbConfig)`：先迁移再 `std::make_unique<SqliteDatabase>(path)`；迁移列表与数据库操作 |
| `src/db/ITransaction.hpp` | 事务接口：`commit()` / `rollback()` |
| `src/db/sqlite/SqliteDatabase.hpp/.cpp` | 单个 `sqlite3*` 连接；构造时设置 `journal_mode=WAL`、`busy_timeout=5000`、`foreign_keys=ON`、`synchronous=NORMAL`；创建所有 Sqlite 仓储成员；析构先释放仓储再关连接 |
| `src/db/sqlite/SqliteMigrator.hpp` | 建 `schema_migrations` 表，逐个读取 SQL 文件、按分号拆分语句、将 `PRAGMA` 放事务外、其余在事务中执行并记录版本 |
| `src/db/sqlite/SqliteStmt.hpp` | sqlite3_stmt RAII 封装：`bindText/bindInt/bindInt64`、`stepRow/stepDone`、`colText/colInt/colInt64/colOptInt64` 等；异常时带 SQLite 错误信息 |
| `src/db/sqlite/SqliteTransaction.hpp/.cpp` | `BEGIN IMMEDIATE`；`commit()`；析构未提交自动回滚。业务层使用 `db_.beginTransaction()` 并手动 commit/rollback |

---

## 5. 后端逐文件实现

### 5.1 认证基础 `src/auth/`

| 文件 | 实现 |
|---|---|
| `JwtUtil.hpp/.cpp` | 静态保存 `secret_`/`issuer_`；`generateAccessToken(userId,role)`：HS256，payload `userId`(string)、`role`(string)、`type:"access"`，`iss`、`iat`、`exp`（2 小时）；`generateRefreshToken(userId)`：`userId`、`type:"refresh"`、`iss`、`iat`、`exp`（7 天）；`verifyAccessToken` 校验 HS256/secret/issuer/type 后返回 `Claims{userId,role}`；refresh 校验返回 userId。异常全部捕获返回 `nullopt` |
| `PasswordHash.hpp/.cpp` | `generateSalt()` 用 `RAND_bytes` 生成 16 字节随机盐并转十六进制；`hashPassword(password,salt)=hex(SHA256(salt+password))`；`verifyPassword` 重新计算比较 |

### 5.2 公共模块 `src/common/`

| 文件 | 实现 |
|---|---|
| `Config.hpp/.cpp` | 见第 3.3 节。使用 JsonCpp 读取 `drogon::app().getCustomConfig()`，含 `readString()`、`readTemplateId()` 辅助；校验 JWT secret；读取 mail/minio/auth 配置 |
| `Logger.hpp/.cpp` | 轻量自定义日志流/级别（Debug/Info/Warn/Error）；宏 `LOG_INFO << ...`；输出时间、级别、文件行号；用于后端业务日志（注意与 trantor 的 `LOG_*` 宏命名相同，部分翻译单元包含顺序会导致重定义警告） |
| `Response.hpp` | header-only JSON 响应工具：`json(code,body)`、`ok`、`created`、`unauthorized`、`forbidden`、`notFound`、`conflict`、`internalError`、`badRequest`（错误体 `{code,message}`） |
| `Time.hpp` | `timeutil::now()` 获取 Unix 秒级时间戳（所有时间字段均为秒） |
| `ImageUtils.hpp/.cpp` | 图片通用工具：`kMaxImageBytes=5MB`；`detectImageMime()` 按魔数识别 JPEG/PNG/GIF/WebP；`extensionForMime()`；`randomHex(bytes)`（OpenSSL RAND_bytes）；`makeStorageKey(ext)` 生成 UTC `YYYY/MM/<32hex>.<ext>` |
| `MailSender.h/.cpp` | `MailConfig`、`MailResult{success,messageId,errorCode,errorMessage,requestId}`、`MailSender` 线程安全单例。`init()` 仅在凭据完整时构造腾讯云 `Credential` 与 `SesClient`；`sendTemplate()` 校验发件邮箱/模板 ID/主题/收件人(≤50)，将 `map<string,string>` 用 JsonCpp 序列化成 JSON 字符串传入 `Template.SetTemplateData`，调用 SES `SendEmail`，返回 SDK messageId 或错误码/请求 ID；捕获所有异常。`sendTemplateAsync()` 用 detached `std::thread`，回调在线程中执行并保护异常/线程启动失败（`ThreadStartFailed`）。日志不记录模板变量（避免验证码泄露） |
| `MinioClient.h/.cpp` | 手写 AWS Signature V4（OpenSSL SHA-256/HMAC-SHA256、libcurl）。`ensureBucket()`：HEAD bucket，404 时 PUT 创建，再 PUT `?policy=` 设置匿名只读 `s3:GetObject` 策略；`uploadObject()` PUT 对象，404 时重建 bucket 重试一次；`getObject()` GET 对象并返回内容与 Content-Type/httpStatus；`deleteObject()` 删除对象。签名包含 canonical URI/query/headers（host、x-amz-content-sha256、x-amz-date、可选 content-type）、签名密钥派生、Authorization 头；默认 region `us-east-1`；端点可带 http(s) 前缀或 `useHttps` |

### 5.3 领域模型 `src/models/`

| 文件 | 实现 |
|---|---|
| `User.hpp` | `User`：id、username、bio、passwordHash、salt、email、avatarKey、role、status、usedBytes、createdAt、updatedAt；`UserPublic`：公开字段子集 |
| `Thread.hpp` | 帖子实体 + 列表投影（`ThreadListItem` 含 author、coverKey、isLiked 等）+ 详情结构；`Attachment` 等辅助结构被引用 |
| `Reply.hpp` | `Reply`（含 parentReplyId/isAnonymous/isDeleted）；`ReplyListItem` 含 `username`、`avatarKey`（匿名时置空），供详情/回复列表构造 DTO |
| `Attachment.hpp` | 附件实体（id/userId/threadId/replyId、文件名、storageKey、MIME、大小、sha256、宽高/时长/封面、status、isDeleted、时间）；`AttachmentBrief` 用于归属校验；`AttachmentForRender` 为渲染投影 |
| `EmailVerificationCode.hpp` | 注册验证码记录：id、email、purpose、codeHash、attempts、expiresAt、used、createdAt |
| `Cursor.hpp` | 游标分页键 `{createdAt, id}` |
| `Forum.hpp` | 版块实体：id、name、description、sortOrder、postRoleMin、threadCount、postCount、isDeleted、时间 |
| `Favorite.hpp` | 收藏记录：id、userId、threadId、createdAt |
| `Like.hpp` | 点赞记录：id、userId、targetType、targetId、createdAt |
| `RefreshToken.hpp` | refresh token 记录：id、userId、tokenHash、deviceInfo、expiresAt、revoked、createdAt |
| `Report.hpp` | 举报预留模型：reporterId、targetType、targetId、reason、status、handledBy 等 |

### 5.4 仓储接口 `src/repo/`

| 接口 | 主要方法 |
|---|---|
| `IUserRepository.hpp` | `findById/findByUsername/findByEmail/searchByUsername`；`create`；`updateAvatar/updatePassword/updateBio/updateUserName`；关注：`isFollowing/insertFollow/removeFollow/countFollowers/countFollowing` |
| `IForumRepository.hpp` | `listAll/findById/findByName/create/softDelete` 等 |
| `IThreadRepository.hpp` | 列表/按用户/按点赞/按收藏/搜索/创建/软删除/计数增量/按版块软删除；`ThreadListQuery` 支持 forumId/游标/limit |
| `IReplyRepository.hpp` | 创建、按游标列出（`ReplyListItem`，JOIN users 取用户名/头像）、findById、按目标软删除、计数等 |
| `ILikeRepository.hpp` | `exists/add/remove/countByTarget` |
| `IFavoriteRepository.hpp` | `exists/add/remove/countByThread/listByUser` 等 |
| `IAttachmentRepository.hpp` | 状态机：`createPlaceholder`（status0）→ `markReady`（→1）→ `bindToThread`（→2）；`findPending`/`findForBind`/`findByThread`/`findById`/`findCoverKey`；孤儿清理/硬删除/按版块或帖子软删除 |
| `IRefreshTokenRepository.hpp` | 创建哈希记录、按哈希撤销、按用户全部撤销、删除过期、按哈希查找、列出活动记录 |
| `IEmailVerificationRepository.hpp` | `findByEmail(email,purpose)`、`upsert`、`incrementAttempts`、`markUsed`、`remove`、`deleteExpired` |
| `IMessagingRepository.hpp` | 定义 `MessageItem/ConversationItem/NotificationItem`；私信：新增、历史分页、会话列表、标记已读、未读数、未回复计数；通知：新增、列表、全部已读、未读数 |

### 5.5 SQLite 仓储实现 `src/repo/sqlite/`

每个 `Sqlite*Repository` 使用 `SqliteStmt` 参数绑定，避免 SQL 拼接（列表 IN 占位符由 `buildIn()` 生成）。

| 文件 | 实现重点 |
|---|---|
| `SqliteUserRepository.hpp/.cpp` | SELECT 固定字段映射 `User`；按邮箱/用户名查询；`searchByUsername` 转义 LIKE、限制 1..20；`create` 插入含 avatar_key/role/status；`updateAvatar` 等更新 `updated_at`；关注关系读写与计数 |
| `SqliteForumRepository.hpp/.cpp` | 版块列表按 `sort_order,id`；增删查、名称唯一；软删除 |
| `SqliteThreadRepository.hpp/.cpp` | 大量 SELECT 子查询/投影：作者名、匿名处理、首张附件 `coverKey`、点赞/收藏是否已存在（按 viewerId）；游标分页（`created_at,id`）；搜索标题/内容 LIKE；`softDeleteByForum` 等 |
| `SqliteReplyRepository.hpp/.cpp` | `listByThread` JOIN users 取 username/avatar_key（匿名时清空）；游标按 `(created_at,id)`；按版块/帖子软删除；计数 |
| `SqliteAttachmentRepository.hpp/.cpp` | 状态机条件更新（`WHERE status=0/1`、归属 user、thread_id 为空等）；`findBrief` 校验；绑定事务；软删/硬删/孤儿查询 |
| `SqliteLikeRepository.hpp/.cpp` / `SqliteFavoriteRepository.hpp/.cpp` | 幂等 add/remove 与存在/计数查询；与帖子计数字段在同一事务中更新 |
| `SqliteRefreshTokenRepository.hpp/.cpp` | token_hash 唯一记录；revoke；revokeAllByUser；查活动/按哈希查；清理过期 |
| `SqliteEmailVerificationRepository.hpp/.cpp` | `findByEmail`、UPSERT（同 email+purpose 重置哈希/次数/used/时间）、attempts+1、used=1、DELETE、清理过期 |
| `SqliteMessagingRepository.hpp/.cpp` | 私信会话聚合（按对端取最后一条、未读计数）、消息倒序/游标 before、标记已读、未读总数、未回复计数；通知插入/分页列表/全部已读/未读计数 |

### 5.6 业务服务 `src/service/`

| 文件 | 实现重点 |
|---|---|
| `AuthService.hpp/.cpp` | 注册：邮箱 trim/格式校验、用户名 3–20 Unicode 字符、密码 ≥6、邮箱/用户名唯一；按 `requireEmailCode_` 决定是否校验验证码（6 位数字、哈希 `SHA-256("register:email:code")`、5 分钟过期、60 秒冷却、最多 5 次、一次性、成功后 `markUsed`）；密码盐哈希；创建用户后签发 access/refresh token；refresh token 哈希入库、刷新时撤销旧 token、重用检测；登录校验密码/封禁；`sendRegisterEmailCode` 生成验证码/保存哈希/调用 `MailSender::sendTemplate`，SES 失败返回 `MailDeliveryError` 并删除记录；开关关闭时抛出「邮箱验证码功能已关闭」 |
| `ForumService.hpp/.cpp` | 管理员（role≥2）才能创建/删除；名称 ≤50、描述 ≤200、postRoleMin 0..2；名称唯一；事务创建；删除事务级联软删版块下帖子、回复、附件 |
| `ThreadService.hpp/.cpp` | 列表/搜索/用户帖子/点赞/收藏列表 DTO 构造；`buildDTOs` 读取作者用户名、管理员标记、头像 URL、封面（`CDN_BASE_URL + coverKey`）、点赞/收藏状态；详情返回附件、匿名作者处理、`canDelete`；点赞/收藏切换使用事务更新计数；创建帖子事务绑定附件并校验归属/数量(≤9)；评论/楼中楼校验长度、父回复归属、事务插入并递增 replyCount；删除帖子（作者或管理员）级联软删回复/附件并减计数；匿名规则：游客强制匿名，匿名内容 authorId=0/authorName 占位、头像为空 |
| `UserService.hpp/.cpp` | 详情/资料 DTO（`avatarUrl` = `/files/<avatar_key>`）；修改密码（校验原密码、≥6、不同、事务更新并 revoke 该用户 refresh token）；修改用户名（长度、非重名、唯一约束处理）；修改简介（≤200）；上传头像 `updateAvatar(userId,data,minio)`：5MB/魔数校验、`ImageUtils::makeStorageKey`、`MinioClient.uploadObject`、更新 `users.avatar_key`、清理旧头像对象（失败只记警告）、返回 `/files/<key>` |
| `AttachmentService.hpp/.cpp` | 帖子图片上传：校验登录、非空、≤5MB、魔数 MIME；`sanitizeFilename`；`sha256Hex`；`createPlaceholder` → `MinioClient.uploadObject` → `markReady`；失败清理 DB/对象；返回 `UploadedAttachmentDTO{id,url,mime,size,filename}`；URL 由 `minio.base_url` 拼接（默认 `/files/`） |

### 5.7 控制器 `src/controllers/`

| 文件 | 路由与实现 |
|---|---|
| `AuthController.hpp/.cpp` | `POST /api/auth/register`（JSON）；`POST /api/auth/send-code`（公开）；`GET /api/auth/config`（公开，返回 `{requireEmailCode}`）；`POST /api/auth/login`；`POST /api/auth/refresh`；`POST /api/auth/logout`。`sendRegisterCode` 映射 `RateLimitError→429+retryAfter`、`MailDeliveryError→503`、参数错误→400。注册接受 `code`（也兼容 `emailCode`）；全部构造 `AuthService(db_, requireEmailCode_)` |
| `ForumController.hpp/.cpp` | `GET /api/forums` 公开；`POST /api/forums` 管理员；`DELETE /api/forums/{id}` 管理员（服务层再校验） |
| `ThreadController.hpp/.cpp` | 帖子列表/搜索/详情/创建/删除、我的帖子/点赞/收藏、用户公开帖子/点赞/收藏、点赞/收藏切换、回复列表/创建。构建 JSON 时包含 `authorAvatarUrl`、`attachments` 的完整 URL（`url_` 或默认 `/files/` + storageKey）、`coverUrl`、匿名与管理员标记；创建帖子会触发对作者/评论对象的通知（通过 `db_.messaging().addNotification`）与实时推送；回复创建通知父评论作者/帖子作者 |
| `UserController.hpp/.cpp` | `GET /api/user/{id}`、`GET /api/users/{id}`（公开资料+关注状态/粉丝数）；`POST /api/user/modify/username|bio|password`；`POST /api/user/avatar` 与别名 `/api/user/modify/avatar`（raw body，UserService）；`GET /api/user-search`；`POST /api/users/{id}/follow`。搜索返回用户 `avatarUrl`；`modifyAvatar` 参数错误 400，存储失败 502 |
| `AttachmentController.hpp/.cpp` | `POST /api/attachments/upload`（AuthFilter，需要登录，raw image body → AttachmentService）；`GET /files/{1}/{2}/{3}` 公开：严格校验 path 段（只允许字母数字 `-_.`，拒绝 `.`/`..`），用 MinioClient GET 读取并返回正确 Content-Type、`Cache-Control`，404/502 映射；作为直接访问 8081 的图片回退路径 |
| `ChatController.hpp/.cpp` | `GET /api/messages/conversations`、`GET /api/messages/with/{id}?before=&limit=`、`POST /api/messages/read`、`GET /api/notifications?limit=`、`POST /api/notifications/read`。会话列表返回 peer 名称、未读、互关；历史返回 peer/消息/mutual/unanswered/canSend；标记已读通过 `RealtimeHub` 给对端发送 `read_receipt`；未读数维护 |
| `WsController.hpp/.cpp` | `WS_PATH_ADD("/ws")`；`?token=` 或 `Authorization: Bearer` 校验 access token，失败发送 error 并 `forceClose`；连接成功注册 RealtimeHub 并发 `hello`（未读数）；支持消息类型 `ping`→`pong`、`pm`（发送私信，非互关最多 3 条未回复限制，发送方 `pm_sent`、接收方 `pm` 推送）、`read`、`notifications_read`；连接关闭移除 |
| `LinkPreviewController.hpp/.cpp` | `GET /api/link-preview?url=`：仅 http/https、长度≤2048；阻塞私有/回环/保留地址（SSRF 防护）；异步线程用 libcurl 抓页面（UA、跟随重定向≤3、连接 5s/总 10s、限制 http/https 协议、body 大小限制）；解析 `og:title/description/image/site`、`<title>`、meta description、twitter:image、HTML 实体、相对图片 URL；标题/描述截断；内存缓存（互斥锁，≤300 条）；结果通过 `drogon::app().getLoop()->queueInLoop` 回投递 |
| `realtime/RealtimeHub.hpp` | 单例；`mutex_` 保护 `conns_`（userId→连接列表）与 `userIds_`（连接指针→userId）；支持多设备连接；`add/remove/userIdOf/sendTo`；发送时序列化 JSON 并对失效连接容错 |

### 5.8 全局过滤器 `src/filters/AuthFilter.hpp/.cpp`

- 作为全局 Filter 注册到 Drogon；`doFilter` 先 `isPublic(req)`：
  - 公开：`/api/auth/login|register|refresh|logout|send-code|config`；
  - 游客发帖允许 `POST /api/threads`，但若带 Authorization 头则必须 token 有效（防止过期 token 静默降级为游客）；
  - 公开 GET：`/api/threads`、`/api/threads/...`、`/api/link-preview`、`/api/user-search`、`/api/forums`、`/api/categories`、`/api/users/{id}`（除 `/api/users/me`）、`/files/...`。
- 受保护路由要求 `Authorization: Bearer <accessToken>`；校验后把 `userId`、`role` 以字符串写入 `req->attributes()`；失败返回 `401` JSON（`{code:401,message}`）。
- 其余控制器大多在路由上显式写了 `"AuthFilter"`；即使未写，全局过滤器仍会执行。

---

## 6. 前端逐文件实现 `www/`

### 6.1 启动与路由

| 文件 | 实现 |
|---|---|
| `www/index.html` | 页面骨架、favicon、内联深色主题预读取（`cw.theme2`）、import map（`vue` → `vendor/vue.esm-browser.prod.js`）、按顺序引入 15 个 CSS、`assets/js/main.js` 入口；静态资源带 `?v=20261225-7` 版本参数（用于发布后刷新缓存） |
| `www/assets/js/main.js` | 创建 Vue app，全局注册所有组件（UiIcon/TopBar/SideBar/RightSidebar/ThreadCard/ToastStack/表单弹窗/ImageLightbox 等）；调用 `initTheme/initStore/initRouter/initRealtime/initButtonRipple/initRevealObserver/initGlobalImageZoom`；启动时检查本地 session 的 access token 是否有效，过期则尝试 `refreshSession()`，失败清 session，最后 `app.mount('#app')` |
| `www/assets/js/app.js` | 根组件 App：按 `route.path` 选择页面组件（`/`→ForumHome、`/auth`→AuthPage、`/new`→ThreadCreate、`/me`→MyActivity、`/user/:id`→UserProfile、`/search`→SearchPage、`/messages*`→MessagesPage、`/notifications`→NotificationsPage、`/thread/:id`→ThreadDetail、`/forum/:id`→ForumDetail、其他 NotFound）；用 `<transition mode="out-in">` 与 `:key=route.path` 切换；渲染 TopBar、SideBar、RightSidebar（由页面自身组织布局）、ComposeFab、BackToTop、MobileNav、ToastStack、ImageLightbox |
| `#app` 根布局 | 页面组件（如 ForumHome）内部渲染 `.page-shell` → `.layout` → SideBar / main.center-column / RightSidebar；`.app-root` 在认证页附加 `.is-auth` |

### 6.2 核心模块 `www/assets/js/core/`

| 文件 | 实现 |
|---|---|
| `http.js` | `API_BASE`（`window.CAMPUSWALL_API_BASE`，file: 回退 `http://127.0.0.1:8080`）；`ApiError(message,status,payload)`；`refreshSession()` 用 refresh token 换新 token（单飞 Promise）；`request(path, options)`：自动附带 Bearer、临近过期刷新（60s 余量）、`auth:false` 关闭、`retry:false` 关闭 401 重试；支持 JSON body 与 `raw:true` 的 Blob/File 上传（设置 Content-Type），401 时刷新后重试原请求；统一错误解析 `{message}` |
| `storage.js` | 存储键：`cw.accessToken`（sessionStorage）、`cw.refreshToken`（remember 时 localStorage，否则 sessionStorage）、`cw.user`；`decodeJwt/tokenClaims/isExpiring`；`getSession/saveSession/saveTokens/clearSession`；`updateSessionUsername()`、`updateSessionAvatar()` 更新本地用户并 `notify()` 触发 appState；`getAccessToken/getRefreshToken` |
| `store.js` | 全局响应式 `appState`：`session`（初始 `getSession()`）、`toasts`、`sheetOpen`；`showToast(message,type,timeout)`/`dismissToast`；`handleLogout()` 调后端 logout、清 session、toast、回首页；`initStore()` 订阅 auth 变化与 hashchange |
| `router.js` | 极简 hash 路由：`parseLocation()` 解析 path/query；`route` reactive；`navigate(path, query)` 构造 hash 并跳转（相同 hash 时手动刷新 route 并滚动顶部）；`initRouter()` 监听 hashchange 更新 route 并滚顶 |
| `ws.js` | 实时连接：`rtState{connected, unreadMessages, unreadNotifications, lastPm, lastNotification}`；`connectRealtime()` 用当前 access token 建立 `/ws?token=` WebSocket；断线指数退避重连（最长 15s）；`wsSend/disconnectRealtime/onRealtime/isRealtimeOpen/initRealtime`；收到 `hello` 更新未读；收到 `pm/pm_sent/read_receipt/notification/notifications_read_ok` 等更新状态并派发给监听者，显示 toast |
| `theme.js` | 主题：`currentTheme` ref；`resolveTheme()` 读 `cw.theme2`/系统偏好；`initTheme()` 应用 `data-theme`；`setTheme`/`toggleTheme(event)` 在点击位置做圆形扩散切换动画（View Transitions 可用时）并保存 localStorage |
| `ui.js` | 响应式抽屉状态 `drawerOpen`，`openDrawer/closeDrawer/toggleDrawer` |
| `utils.js` | `initialOf`（用户名首字符/首字）、`avatarTone`（按文本哈希选择色板）、`timeAgo`、`formatDateTime`、`roleLabel`、`displayName`、`debounce`、`stripAttachmentTokens`（移除正文里的 `attachment:<id>` 占位） |
| `markdown.js` | 轻量 Markdown → HTML：先转义 HTML，支持标题/粗体/斜体/删除线/行内代码/代码块/引用/列表/链接/图片/自动链接/@提及；`safeUrl()` 只允许 http(s)/mailto/相对路径/`#`/data:image；防 XSS |
| `mention.js` | `findMentionTrigger(text,cursor)` 找 @ 触发区间；`insertMention()` 替换为 `@username ` 并返回新光标；`splitMentions()` 拆分文本供 LinkText 渲染 @ 跳转 |
| `linkify.js` | 链接切分：`splitLinks(text)` 返回文本/链接段；`firstLink(text)` 找首个链接用于 LinkPreview；`hostOf(url)` 取域名 |
| `ripple.js` | 全局按钮点击波纹：`pointerdown` 匹配 `RIPPLE_SELECTOR`（btn/compose-fab/back-to-top 等），在按钮内加 `.btn-ripple` span，600ms 后移除。**定位修复**：仅当 `getComputedStyle(target).position === 'static'` 时才加 `.btn-ripple-host`；fixed/absolute 元素只加 `.btn-ripple-clip`，避免把 fixed 发帖按钮/回到顶部改成 relative 导致点击消失 |
| `fx.js` | `prefersReducedMotion`；`burstParticles(anchorEl,options)` 点赞粒子动画；`openLightbox(img)`；`initGlobalImageZoom()` 全局点击图片放大；`initRevealObserver()` IntersectionObserver 给 `.reveal` 加 `.is-in` |

### 6.3 服务层 `www/assets/js/services/`

| 文件 | 导出的 API 调用 |
|---|---|
| `auth.js` | `login(payload)`、`register(payload)`、`logout(refreshToken)`、`sendRegisterEmailCode(email)`（`POST /api/auth/send-code`）、`getAuthConfig()`（`GET /api/auth/config`，auth:false） |
| `forums.js` | `listForums()`、`createForum(payload)`、`deleteForum(forumId)` |
| `threads.js` | 列表/搜索/详情/创建/删除/点赞/收藏/评论列表/评论；我的帖子/点赞/收藏；用户公开帖子/点赞/收藏；统一 `cursorParams`、`buildQuery` 和列表解包 |
| `user.js` | `getUserDetail(userId)`（登录，账号设置）、`updateUsername/updateBio/updatePassword`、`uploadAvatar(file)`（raw multipart? 实际 raw 二进制带 `filename` 查询参数）、`getUserProfile(userId)`（公开）、`searchUsers(keyword)`（不重试、公开）、`toggleFollow(userId)` |
| `messages.js` | `listConversations()`、`getConversation(peerId,{limit,before})`、`markConversationRead(peerId)`、`listNotifications(limit)`、`markNotificationsRead()` |
| `preview.js` | `getLinkPreview(url)` |
| `attachments.js` | `uploadImage(file)`：`POST /api/attachments/upload?filename=...`，raw body、contentType=file.type，返回 `{attachmentId,url,mime,size,filename}` |

### 6.4 组件 `www/assets/js/components/`

| 文件 | 实现 |
|---|---|
| `UiIcon.js` | 内联 SVG 图标库（`ICONS` 映射：home/flame/search/user/mail/comment/heart/bookmark/share/edit/etc 及 upload 等），`UiIcon` 组件按 name/size 渲染 `v-html` SVG |
| `TopBar.js` | 顶部栏：品牌 Logo、导航（首页/发现/热门/关注）、搜索框（防抖搜索帖子与用户，显示建议下拉）、主题切换、登录/注册入口或用户菜单（私信/通知未读徽标、个人主页/设置/退出）；登录态头像是 `.avatar` + `img.avatar-img` 或首字母；`watch` 当前 userId 调 `getUserDetail()` 并用 `updateSessionAvatar` 同步本地会话头像 |
| `SideBar.js` | 左侧栏：导航、分类版块（`listForums`）、我的入口、社区标签与统计、底部当前账号卡片（头像 URL 或首字母）；响应式抽屉复用；监听 `cw:forums-changed` 重载 |
| `RightSidebar.js` | 右侧栏：热门话题排行（按赞/评论分数排序）、活跃用户/推荐关注（`searchUsers`，关注切换）、社区公告、社区实时数据（帖子/版块数量等） |
| `MobileNav.js` | 移动端底部导航（首页/版块/搜索/我的）；在 auth/new 页隐藏；显示未读角标 |
| `ComposeFab.js` | 右下角悬浮发帖按钮；`hidden` 在 auth/thread/messages/notifications 隐藏，**当前 `/new` 也保留可见**（避免点击后消失的体验问题）；点击进入 `#/new`；在 `/new` 再次点击滚回 `#compose-title`/表单顶部；点击波纹由 ripple.js 处理，fixed 位置不再被破坏 |
| `BackToTop.js` | 滚动超过阈值显示回到顶部按钮（fixed，bottom 96px），点击平滑滚顶；受 ripple.js 定位修复保护 |
| `ThreadCard.js` | 帖子列表卡片：头像（`thread.authorAvatarUrl` 或首字母）、作者/等级/管理员标记/匿名/热门/精华/版块 tag、标题、预览、封面（coverUrl）、标签、点赞/收藏切换（乐观更新+失败回滚+toast）、评论/分享、浏览量、跳转等 |
| `ThreadCard` 子逻辑 | 封面字段兼容 `coverUrl/cover/coverKey`；`hashtags` 从正文提取；`level` 根据作者/内容计算（视觉等级）；点击时未登录提示登录 |
| `InfiniteScroll.js` | 观察哨兵元素（IntersectionObserver）在接近底部时触发 `load` 事件；`hasMore`/`loading` 控制；组件卸载清理 |
| `CaptchaBox.js` | 登录图形验证码：Canvas 随机 4 位字符（模糊/干扰），点击刷新，`validate(value)` 不区分大小写校验 |
| `CreateForumModal.js` | 管理员创建版块弹窗：表单 name/description/postRoleMin（是否仅管理员发帖），校验、提交、错误处理，Esc 关闭与焦点管理 |
| `DeleteForumModal.js` | 删除版块确认弹窗：展示版块名，确认调 `deleteForum`，错误显示，成功后 toast 并 emit |
| `DeleteThreadModal.js` | 删除帖子确认弹窗：确认调 `deleteThread`，emit 成功后跳转/刷新 |
| `ImageLightbox.js` | 全局图片灯箱：`initGlobalImageZoom` 点击图片触发 custom event；`open`/`src`/`alt`，缩放动画、Esc/背景关闭、焦点返回 |
| `LinkPreview.js` | 帖子详情链接预览卡片：watch url → `getLinkPreview`，显示站点/标题/描述/缩略图，图片失败隐藏 |
| `LinkText.js` | 文本中的链接与 @提及渲染：`splitLinks` + `splitMentions`，点击 @ 用户名用 `searchUsers` 精确查找后跳用户页；链接可点击 |
| `SearchBox.js` | 轻量搜索框组件（UI 展示/占位，部分页面直接用 TopBar 的搜索实现） |
| `ToastStack.js` | 全局 toast 堆叠：`.toast-stack` / `.toast.toast--success|error|info`，显示 `appState.toasts` |
| `AccountSettings.js` | 账号设置：加载当前用户资料；**个人头像**卡片（`avatarInput` 隐藏文件输入、`pickAvatar/onAvatarPick` 校验格式/5MB、`uploadAvatar`、更新 `profile.avatarUrl`、`updateSessionAvatar` 同步顶栏/侧栏、头像预览与错误）；用户名/简介/密码表单校验保存；密码修改后 `clearSession` 并跳登录；头像 URL 为空时显示首字母 |
| `AccountSettings` 模板 | `.settings-profile` 概览、头像上传卡片、用户名卡片、简介卡片、修改密码卡片；所有错误用 `.field-error`/`.form-alert` |

### 6.5 页面 `www/assets/js/pages/`

| 文件 | 实现 |
|---|---|
| `AuthPage.js` | 登录/注册页（分栏品牌布局）：`initialMode` 读 query.mode；表单 username/password/confirm/email/emailCode/captcha/remember；字段校验、提交 loading、错误提示；注册成功后 `saveSession` 并按 safe redirect 跳转；**邮箱验证码**：`getAuthConfig()` 读取 `requireEmailCode`（默认 true）；为 false 时隐藏验证码字段和发送按钮、注册 payload 不带 code、校验跳过；为 true 时支持发送按钮 60 秒倒计时、429 retryAfter 处理、`code` 校验；登录保留 Canvas 图形验证码；模块卸载清 interval；背景随机图失败回退 |
| `ForumHome.js` | 首页：欢迎区、热门轮播、Tab（最新/版块/热门/关注）；版块列表加载（admin 创建/删除弹窗）；帖子列表游标分页+无限滚动；热门/关注/最新过滤；新帖提示条（定时/可见性检测新帖、刷新）；管理员创建/删除版块回调；页面卸载定时器清理 |
| `ForumDetail.js` | 版块详情：解析 `route.path` id；加载版块与帖子列表；管理员/权限判断（`adminOnly`、`canPost`）、版主发帖限制提示；新帖提示；无限滚动；发帖入口携带 `forumId`；管理员按钮 |
| `ThreadDetail.js` | 帖子详情：加载帖子/版块/评论；Markdown 渲染正文并移除附件占位符；附件网格显示（图片/文件）、链接预览；点赞/收藏（乐观更新）、分享（复制/原生分享 Web Share）、举报/删除入口（作者/管理员）；评论区树形组织（根评论+楼中楼）、分页加载、@提及输入、匿名复选框、回复提交/错误、作者/评论头像（`authorAvatarUrl` 或首字母）；登录跳转；删除弹窗；分享菜单点击外部关闭；`onBeforeUnmount` 清理 |
| `ThreadCreate.js` | 发帖页：加载版块并按用户角色/URL query 选默认版块；标题/正文/Markdown 工具栏/分栏预览/折叠；标签选择（最多4，追加到正文）；@ 提及候选；**图片上传**：`pickImage`、`onPickFiles`（最多4、JPG/PNG/GIF/WebP、5MB）、`uploadPickedImage` 调 `uploadImage`、对象 URL 预览、上传中/失败状态、移除释放 URL、提交前拦截上传中/失败；提交 payload `{forumId,title,content,isAnonymous,attachmentIds}`；成功 navigate 到详情；校验错误 toast + 滚动；未登录游客可发、上传按钮禁用；`onBeforeUnmount` 释放对象 URL |
| `UserProfile.js` | 公开用户主页：按 `/user/{id}` 加载 `getUserProfile` 与用户帖子/点赞/收藏（分页）；关注/互关/回关操作；Tab 切换与各自空态；头像（`profile.avatarUrl` 或首字母）；自己主页显示账号设置入口，其他用户显示私信/关注 |
| `MyActivity.js` | 我的页面：tabs `posts/likes/favorites/settings`；帖子/点赞/收藏列表分页与空态；`settings` 渲染 `AccountSettings`；未登录显示登录引导；页面标题/副标题随 tab 切换（设置副标题包含头像等） |
| `SearchPage.js` | 搜索页：按 query.q 搜索帖子/用户两个 tab；关键词输入防抖/提交；热门标签建议；帖子游标分页/用户列表；版块名映射；搜索类型切换 |
| `MessagesPage.js` | 私信页：会话列表（未读）、会话历史（分页/加载旧消息）、互关/未回复限制提示、发送消息（WebSocket `pm`）、已读上报、实时监听 `pm/pm_sent/read_receipt` 更新消息与未读；滚动到底部；未登录提示 |
| `NotificationsPage.js` | 消息提醒页：加载通知（`listNotifications`）、按 kind 显示评论/点赞/收藏图标文案、标记全部已读（POST 或 WS）、空态/未登录提示；监听 `rtState` 更新 |
| `NotFound.js` | 404 占位页面，提供返回首页链接 |

### 6.6 样式层 `www/assets/css/`

按 `index.html` 顺序加载：

| 顺序 | 文件 | 职责 |
|---|---|---|
| 1 | `base.css` | CSS 变量、重置、通用按钮/输入/图标/头像、骨架屏、基础动画与过渡；头像图片 `.avatar-img` / 各头像容器 `overflow:hidden` 的规则 |
| 2 | `layout.css` | `.page-shell/.layout`、TopBar、左右侧栏、底部移动导航、悬浮发帖按钮 `.compose-fab`、Toast 堆叠等页面骨架 |
| 3 | `components.css` | 搜索框、帖子行、版块行、状态页、表单、帖子详情、评论、附件网格（**不裁剪保持比例**：`.attachment-image` 不设固定宽高比，`img` 自适应最大 480px 高）、菜单、弹窗、骨架等 |
| 4 | `pages.css` | 首页 Tab、栏目标题、搜索头、个人页头等页面级布局 |
| 5 | `auth.css` | 登录/注册分栏品牌式页面、验证码行 `.code-row`、发送验证码按钮 `.code-send-btn`、倒计时禁用态、响应式隐藏品牌面板等 |
| 6 | `polish.css` | 精修：头像配色、渐变、卡片细节、按钮效果、徽章等 |
| 7 | `effects.css` | 毛玻璃、阴影、过渡与动效增强层 |
| 8 | `settings.css` | 账号设置卡片、头像上传行 `.avatar-upload-row`/`.avatar-upload-actions`/预览、响应式布局 |
| 9 | `profile.css` | 用户主页 hero、头像、Tab、帖子列表样式 |
| 10 | `calm.css` | 简洁论坛皮肤：纯白细线信息优先（覆盖前层部分修饰） |
| 11 | `responsive.css` | 平板/手机断点；移动底部导航、`compose-fab` 位置调整等 |
| 12 | `dark.css` | `html[data-theme="dark"]` 深色主题颜色覆盖，不改布局 |
| 13 | `theme.css` | Aurora 现代社区设计系统（非 auth 页），深色磨玻璃等；包含按钮动画、波纹 `.btn-ripple-host`/`.btn-ripple-clip`、Reveal、页面过渡、灯箱、粒子以及 **fixed 元素定位保护** |

### 6.7 静态资源

| 文件 | 说明 |
|---|---|
| `www/favicon.ico` | 浏览器站点图标 |
| `www/assets/images/apple-touch-icon.png`、`favicon-16.png`、`favicon-32.png`、`favicon-48.png`、`favicon-64.png`、`favicon-192.png` | 各尺寸站点/桌面/移动图标 |
| `www/assets/images/school-logo.png` | 南浔高级中学校徽；用于 TopBar 品牌、登录页品牌区和水印、登录页背景徽章 |
| `www/vendor/vue.esm-browser.prod.js` | 本地 Vue 3 ESM 浏览器生产包（import map 映射为 `vue`），无需 npm 构建 |

---

## 7. 部署与运维文件

| 文件 | 技术实现 |
|---|---|
| `deploy/nginx/campuswall.conf` | nginx 站点：8080 default_server；`upstream campuswall_backend`（127.0.0.1:8081 keepalive 16）与 `campuswall_minio`（9000）；map Upgrade/Connection；`/files/` 用 `limit_except GET HEAD` 只读并 proxy 到 `http://campuswall_minio/campus-wall/`、`Host:127.0.0.1:9000`、Cache-Control 30 天；`= /ws` WebSocket Upgrade、读超时 3600s；`/api/` 与 `/` 反代后端；`client_max_body_size 20m`、记录 access/error log |
| `deploy/systemd/campuswall.service` | 后端本地 systemd：`User/Group=chuanyuuu`，`WorkingDirectory=/home/chuanyuuu/projects/CampusWall`，`ExecStart=/home/.../build/campuswall`，异常退出自动重启 2 秒；`After/Wants minio-campuswall.service` |
| `deploy/systemd/minio-campuswall.service` | MinIO systemd：`minio-user`，`EnvironmentFile=/etc/default/minio-campuswall`，`ExecStart=/usr/local/bin/minio server $MINIO_OPTS $MINIO_VOLUMES`，LimitNOFILE=65536，自动重启 |
| `deploy/minio/minio.env.example` | `/etc/default/minio-campuswall` 模板：`MINIO_ROOT_USER`、`MINIO_ROOT_PASSWORD`、`MINIO_VOLUMES=/var/lib/minio/campus-wall`、`MINIO_OPTS="--address 127.0.0.1:9000 --console-address 127.0.0.1:9001"`；不含真实密钥 |
| `deploy/README.md` | 部署操作记录：安装 nginx、MinIO 社区版下载与校验、数据目录、环境变量、创建 systemd 服务、nginx 站点软链、启动顺序与排障说明；强调本地 `config/config.json` 不上传 |
| `README.md` | 项目总文档（架构、目录、配置、数据库、权限、认证、接口总览/详细说明、前端路由、开发与部署、最小调用流程）；已补充邮箱验证码开关、图片/头像上传、nginx/MinIO/systemd 说明 |
| `.gitignore` | 忽略 build/、编译产物、数据库/日志、`config/config.json`、`.env`、node_modules、编辑器缓存等；确保密钥和本地数据不进入 Git |
| `.vscode/c_cpp_properties.json` | VS Code C++ IntelliSense 配置（Linux，gnu++17 cppStandard，gcc，includePath `${workspaceFolder}/**`；实际项目使用 CMake C++20，此文件仅编辑器辅助） |
| `docs/TECHNICAL_IMPLEMENTATION.md` | 本文档（所有文件技术实现与关键流程说明） |

### 7.1 本地 MinIO / nginx 状态（当前环境）

- MinIO Community `RELEASE.2025-09-07T16-13-09Z`，`/usr/local/bin/minio`；systemd `minio-campuswall.service`；API 127.0.0.1:9000、Console 9001；数据 `/var/lib/minio/campus-wall`；`/etc/default/minio-campuswall` 权限 600，与 `config/config.json` 中的 `custom_config.minio` 凭据一致。
- nginx 1.28.3：`/etc/nginx/sites-available/campuswall` 软链到 `deploy/nginx/campuswall.conf`；`sites-enabled/default` 已移除；对外 8080。
- 后端 `campuswall.service`：工作目录根目录；使用根目录 `campus.db`（真实数据），不要同时手动运行另一个使用同一 8081 的实例。
- 启动顺序：MinIO → nginx → campuswall；`systemctl restart campuswall` 生效后端改动。

---

## 8. 关键业务流程与实现细节

### 8.1 注册与邮箱验证码开关

- 配置键：`custom_config.auth.requireEmailCode`（默认 true；**当前 `false`**）。
- 读取：`AppConfig.auth.requireEmailCode` 由 `loadConfig()` 解析；main 传给 `AuthController`；AuthController 在其构造的 `AuthService` 中传递 `requireEmailCode_`。
- 公开接口 `GET /api/auth/config` → `{"requireEmailCode": <bool>}`；`AuthPage` 的 `loadAuthConfig()` 调用后决定是否显示邮箱验证码字段；默认 true，获取失败保持 true。
- 关闭时：
  - `AuthService::registerUser` 跳过整个验证码校验块（不要求 code、不写 email_codes）；
  - `AuthService::sendRegisterEmailCode` 立刻抛 `runtime_error("邮箱验证码功能已关闭")`，Controller 返回 400；
  - 前端 `validateAll` 字段列表、`validateField('emailCode')`、`sendCode()`、注册 payload 都按 `emailCodeRequired=false` 跳过/隐藏对应 UI。
- 开启时：
  - `sendRegisterEmailCode` 校验邮箱格式、邮箱未注册、60 秒冷却（利用 `email_verification_codes.created_at` 记录；返回 `RateLimitError` → HTTP 429+retryAfter）；
  - 6 位验证码由 `RAND_bytes` 生成；哈希 `SHA-256("register:"+email+":"+code)`；5 分钟有效；`upsert`；
  - 调用 `MailSender::sendTemplate({email}, {"code": code, "minutes":"5"}, "【南浔高级中学校园墙】注册验证码", 0)`；失败时删除当前 code 记录；`NotInitialized`/`InvalidArgument` 映射为「邮件服务尚未配置…」→ 503；其他错误映射为「验证码邮件发送失败…」→ 503；
  - 注册校验：6 位数字；记录存在且未 used；未过期（过期则 remove）；`attempts < 5`；哈希匹配否则 attempts+1；成功后创建用户并在成功后 `markUsed(emailCodeId)`；
  - 发送成功后前端 `startCodeCooldown(retryAfter=60)`，每秒减 1，倒计时结束恢复；`sendCode()` 在 `codeSending || codeCooldown>0` 时直接 return，按钮 `:disabled`。
- 如需重新开启：`config.json` 改 `"requireEmailCode": true` → `cmake --build build` 同步配置 → `sudo systemctl restart campuswall`。SES 配置需先补齐且 template 含 `{{code}}`、`{{minutes}}`。

### 8.2 登录与令牌

- 登录 `AuthService::login`：`findByUsername` → `PasswordHash::verifyPassword` → `status==1` 禁言检查 → 签发 access/refresh；refresh token 哈希写入 `refresh_tokens`（每个用户单条有效记录）。
- `POST /api/auth/refresh`：`JwtUtil::verifyRefreshToken` → 查询哈希记录；若已撤销判定为重用，撤销该用户所有 refresh token 并报安全异常；否则撤销旧 token、查用户、签发新的 access/refresh。
- 前端：`storage.saveSession` 保存 access 到 sessionStorage，refresh 根据记住我放 localStorage/sessionStorage；`http.request` 在 access 到期前 60 秒自动 `refreshSession()`；收到 401 且允许重试时换新 token 重发原请求；刷新 Promise 单飞避免并发重复刷新。
- 登录图形验证码只在前端 `CaptchaBox` 校验；后端登录不校验该图形码（当前实现）。邮箱验证码为后端控制（当前关闭）。

### 8.3 发帖、附件与图片显示

- `ThreadCreate.js` 选中图片即调用 `POST /api/attachments/upload?filename=...`；请求体为原始文件二进制（`http.js` raw 模式，Content-Type 为文件类型）。响应 `{attachmentId,url,mime,size,filename}` 保存在 `localImages`（status=done）。
- 后端 `AttachmentService::uploadImage`：登录用户（userId 来自 AuthFilter 属性）；非空；≤5MB；`ImageUtils::detectImageMime` 魔数识别 JPEG/PNG/GIF/WebP；`makeStorageKey` 随机生成 UTC `YYYY/MM/hex.ext`（不可猜）；`createPlaceholder` 写 attachments status0 → `MinioClient.uploadObject` → `markReady` status1；失败硬删记录/对象；返回 URL = `minio.base_url`（默认 `/files/`）+ storageKey。
- 发帖 `POST /api/threads` 带 `attachmentIds`；`ThreadService::createThread` 在事务内 `attachments().findForBind(userId, ids)` 校验数量（≤9）、归属、status=1、未绑定，然后创建帖子并 `bindToThread`（→2，绑定 thread_id）；用户不传附件 ID 时正常发帖；游客携带附件 ID 被拒；`ThreadController` 详情返回 `attachments[{id,url,mime}]`，列表用首张图片的 storage_key 拼 `coverUrl`。
- `/files/`：
  - nginx 8080：`location ^~ /files/` 只允许 GET/HEAD，proxy 到 MinIO bucket（bucket 策略允许匿名 `s3:GetObject`），缓存 30 天；
  - Drogon 直接访问 8081：`AttachmentController::serveFile` 路由 `/files/{1}/{2}/{3}`（GET 公开，AuthFilter `/files/` GET 放行）；校验路径段后 `MinioClient::getObject` 读取对象并返回原 Content-Type；404/502 映射；因此两种入口都能显示。
- 附件显示样式：`components.css` 中 `.attachment-image` 不再固定 `aspect-ratio:16/10`，`img` 使用 `width:auto;height:auto;max-width:100%;max-height:480px;object-fit:contain`，保留原始比例（修复方形图片被裁剪问题）。

### 8.4 个人头像上传与全站显示

- 入口：`AccountSettings.js` 新增「个人头像」卡片：`avatarUploading`、`avatarError`、隐藏 `avatarInput`；`pickAvatar()` 点击输入；`onAvatarPick` 校验 JPG/PNG/GIF/WebP 且 ≤5MB，调用 `uploadAvatar(file)`（`POST /api/user/avatar?filename=...`，raw body，Bearer）；成功更新 `profile.avatarUrl` 并 `updateSessionAvatar(avatarUrl)`，失败在卡片内与 toast 提示；按钮在上传中禁用。
- 后端 `UserController::modifyAvatar`（路由 `/api/user/avatar`、别名 `/api/user/modify/avatar`，`AuthFilter`）：取 `userId` 属性；body → `UserService::updateAvatar(userId, data, minio_)`。
- `UserService::updateAvatar`：校验用户存在、非空、≤5MB、魔数；生成 `YYYY/MM/hex.ext` 对象键；`MinioClient.uploadObject`；`users().updateAvatar(userId,key)`；成功后删除旧 `avatar_key` 对象（尽力删除，失败 warn）；返回 `/files/<key>`。失败时清理新对象并返回 502（参数/格式/大小 → 400）。
- `UserService::getUserDetail` 返回 `avatarUrl = avatarKey.empty()? "" : "/files/"+avatarKey`；`UserController::getPublicUser` 也返回该字段；`searchUsers` 每条用户返回 `avatarUrl`。
- 匿名保护：`ThreadService::getThreadDetail`、`buildDTOs`、`listReplies` 仅对非匿名作者设置 `authorAvatarUrl="/files/"+avatarKey`；匿名内容头像字段为空字符串（前端回退首字母）。
- 前端头像字段：
  - TopBar：`avatarUrl` 来自 `appState.session.user.avatarUrl`；watch userId 时 `getUserDetail` 同步到 `updateSessionAvatar`（持久化 `cw.user`）；头像区域用 `<img class="avatar-img" v-if="avatarUrl">`，否则首字母；下拉菜单同理；
  - SideBar：读取 session 的 `avatarUrl`；AccountSettings 上传后 `updateSessionAvatar` 触发 appState/session 更新；
  - UserProfile：`profile.avatarUrl`（`getUserProfile` 返回）；
  - ThreadCard：`thread.authorAvatarUrl`；
  - ThreadDetail：`thread.authorAvatarUrl`、`threadItem.root.authorAvatarUrl`、`child.authorAvatarUrl`；
  - AccountSettings 概览与上传预览；
  - CSS：`base.css` 为 `.avatar/.post-avatar/.thread-avatar/.reply-avatar` 加 `overflow:hidden`，子 `.avatar-img` 设置 `width/height:100%;object-fit:cover;border-radius:inherit`。
- 头像和帖子附件的存储键共享 MinIO bucket `campus-wall`；上传不创建 attachment 记录（头像独立）；旧头像对象自动清理（测试已覆盖）。
- 测试：独立数据库副本中 API 上传/替换旧对象删除/匿名不泄露；Edge 浏览器上传后设置预览、顶栏、侧栏、个人主页、帖子列表、帖子详情、评论均加载 `naturalWidth>0`。

### 8.5 互动、通知与实时（私信/关注）

- `ThreadController` 创建帖子/评论后，对非匿名帖子作者、父评论作者调用 `pushInboxNotification`（写入 notifications，并通过 `RealtimeHub::sendTo` 推送 `{type:"notification",...}`；跳过自己/匿名目标）。
- `ChatController` REST 会话/历史/标记已读/通知列表/全部已读；`WsController` WS 实时发 `pm`（写入 messages 后向发送方 `pm_sent`、接收方 `pm`+未读数）、`read`、`notifications_read`、`ping`；非互关最多连续 3 条未回复（`countUnansweredFrom`），达到限制提示；互关可无限发送；`RealtimeHub` 为进程内连接表，多设备连接均收到。
- 前端 `core/ws.js` 自动重连（指数退避至 15s）、`rtState` 未读数、通知/私信事件 toast 与页面刷新；`MessagesPage` 在收到事件时实时更新。
- 关注关系：`follows` 表 + `IUserRepository`；`UserController::toggleFollow` 返回 following/followsMe/mutual/followerCount/followingCount；互关是私信无限制/互关提示依据。
- 链接预览：`LinkPreviewController` 独立异步、防 SSRF（阻止回环、私有、链路本地、保留地址及解析后的 IP），只接受 http/https，限制重定向/超时/响应大小，抽取 OG/Twitter 元数据；前端 `LinkPreview.vue`（实际上 `.js`）按 url 加载卡片。见 `README.md` 对应接口说明。

### 8.6 点赞、收藏、删除与游标分页

- 点赞/收藏：Repository 幂等 add/remove，`ThreadService` 在事务中调用并增减 `threads.like_count/favorite_count`；接口返回最新计数；前端 ThreadCard/ThreadDetail 乐观更新，失败回滚+toast。
- 删除帖子：作者或 role≥2 管理员；事务：软删帖子、回复、附件，`forums.thread_count` 减 1；删除版块（管理员角色≥2）事务级联软删版块下帖子、回复、附件并软删版块本身。
- 帖子列表：`ThreadListQuery`（forumId、cursor `{createdAt,id}`、limit）传 SQL；按创建时间/id 游标分页；热门/最新由前端通过 `sort`/`tab` 参数与 `listThreads` 结果组合（`ForumHome` 逻辑）；搜索使用标题/内容匹配；附件封面在 SQL 中用子查询取首张图片的 storage_key。
- 匿名：`ThreadService` 对匿名/游客强制匿名返回 `authorId=0`、`authorName` 匿名占位、`authorAvatarUrl` 空；前端匿名内容不渲染作者主页链接；请求携带失效 token 的游客发帖被 AuthFilter 拒绝 401。

### 8.7 前端交互与最近修复

- 按钮波纹 `ripple.js`：`pointerdown` 时对 static 按钮加 `.btn-ripple-host`（relative+overflow hidden），对 fixed/absolute 元素只加 `.btn-ripple-clip`（overflow hidden）；CSS `theme.css` 中为 `.compose-fab.btn-ripple-host`/`.back-to-top.btn-ripple-host` 额外强制 `position: fixed !important`。解决的问题：此前 `.btn-ripple-host` 的 `position: relative !important` 会在点击瞬间把右下角发帖 FAB/回到顶部按钮拉回文档流，按钮消失且链接点击失效。
- `ComposeFab.js`：当前只在 `/auth`、`/thread/`、`/messages*`、`/notifications` 隐藏；在 `/new` 保留可见；绑定 `@click="onComposeClick"`：已在 `/new` 时滚动到 `#compose-title`/表单顶部，否则由原生 `<a href="#/new">` 跳转。`#/new` 不会再“点击后消失”。
- 表单反馈：ThreadCreate 未通过校验或请求失败时同时 toast 提示并滚动到第一个 `.field-error`；AuthPage 发送验证码按钮 60 秒倒计时、禁用态和退避；注册/登录错误显示在表单顶部 `.form-alert` 并抖动。
- `index.html` 资源版本当前 `?v=20261225-7`；前端修改后若需强制刷新，可用 Ctrl+F5（静态文件由 Drogon 动态读取根目录 `www/`；`cmake --build build` 同时同步到 `build/www/`）。
- 主题切换：`theme.js` 默认深色（`cw.theme2` 可设 light/dark），`dark.css` 覆盖颜色；`TopBar` 月亮/太阳按钮触发圆形扩散动画。

---

## 9. 安全设计与运维提醒

- `config/config.json` 包含 JWT secret、MinIO access/secret key（本地生成），被 `.gitignore` 忽略；不要提交到 GitHub。`deploy/` 模板只含占位符。
- 密码为 `SHA-256(salt + password)` 六角十六进制，非 bcrypt/Argon2；生产建议升级慢哈希。
- JWT access token 2h 无状态；改密/登出撤销 refresh token；旧 access 在到期前仍可能有效；对安全要求高可缩短有效期或加黑名单/版本号。
- 当前注册邮箱验证码关闭（`requireEmailCode=false`）；SES 凭据为空；开启前填 `secretId/secretKey/fromEmail/defaultTemplateId`，模板需 `{{code}}`/`{{minutes}}`。
- MinIO bucket 设置为匿名 `s3:GetObject`（图片/头像公开可读，URL 使用 32 位随机对象名）；上传只通过受登录保护的 API，nginx `/files/` 仅 GET/HEAD；不要将 MinIO 管理端口暴露公网（当前仅 127.0.0.1:9000/9001）。
- `LinkPreviewController` 对 URL 做 SSRF 防护（阻止内网/回环/保留地址，协议限制 http/https，限制重定向、超时、响应体），但仍建议在部署层对出站访问做额外防火墙约束。
- 上传校验：文件头魔数（JPEG/PNG/GIF/WebP）、5MB 上限；附件文件名仅元数据，对象键随机；不可上传 SVG/HTML 等；`/files/` 仅 GET。`client_max_body_size 20m` 与 Drogon 配置一致。
- WebSocket `/ws` 通过 query token 或 Authorization 头验证 access token；token 放在 query 会出现在 nginx 日志中，生产可改用短期 ticket/避免记录敏感 query。
- `systemctl restart campuswall` 后日志可能滞后刷新（stdout 未 line-buffer）；可设置 `Stdout`/日志刷新或查看 journal。MinIO/nginx/campuswall 已 enable 开机自启（WSL systemd）。
- 本地数据：根目录 `campus.db` 为真实数据，`build/campus.db` 为旧构建副本；systemd 服务固定使用根目录数据；不要同时启动手动 `./build/campuswall`（端口/DB 冲突）。

---

## 10. 验证与常用命令

```bash
# 构建（源码/配置/前端同步）
cd /home/chuanyuuu/projects/CampusWall
cmake --build build -j 4

# 服务状态 / 重启
systemctl status campuswall nginx minio-campuswall --no-pager
sudo systemctl restart campuswall
sudo journalctl -u campuswall -n 100 --no-pager

# 公开状态
curl http://localhost:8080/api/auth/config     # {"requireEmailCode":false}
curl http://localhost:8080/api/forums
curl -I http://localhost:8080/files/2026/12/<key>.jpg

# 直接访问后端（不经 nginx，图片也支持）
curl http://127.0.0.1:8081/api/forums
```

已验证范围（2026-12-25）：

- CMake 完整编译通过；前端 JS 模块 `node --check` 语法检查通过。
- 后端测试：注册/登录、邮箱验证码关闭/开启两态（开启时缺 code 拒绝、关闭时无 code 可注册且 send-code 400「邮箱验证码功能已关闭」）；上传/替换头像、旧对象清理、5MB/非图片校验、匿名内容不泄露头像；帖子/评论头像 DTO；附件 5MB/图片魔数/越权绑定拒绝等。
- 无头 Edge 端到端：注册页在关闭状态隐藏邮箱验证码并可注册；开启状态逻辑保留；头像上传后设置预览/顶栏/侧栏/个人主页/帖子列表/帖子详情/评论头像加载成功；帖子图片上传/详情显示经 nginx 与直连 8081 均 200；真实鼠标点击右下角发帖悬浮按钮→进入 `/new`，按钮保持 fixed 可见，无 JS 异常。
- 测试使用独立数据库副本与临时端口，未改动真实 `campus.db`（当前真实库仍为 7 条帖子、5 个用户、未设置头像的历史状态）；所有测试临时服务/文件已清理，正式 `campuswall.service` 已重启运行。

---

## 11. 附：全部文件索引（按目录）

### 11.1 根 / 部署 / 文档

- `.gitignore`、`.vscode/c_cpp_properties.json`、`CMakeLists.txt`、`README.md`、`docs/TECHNICAL_IMPLEMENTATION.md`
- `deploy/README.md`、`deploy/nginx/campuswall.conf`、`deploy/systemd/campuswall.service`、`deploy/systemd/minio-campuswall.service`、`deploy/minio/minio.env.example`
- 本地但被忽略：`config/config.json`、`campus.db`、`campus.db-shm`、`campus.db-wal`、`build/`、`uploads/`

### 11.2 `sql/sqlite/`

`001_init.sql`、`002_index.sql`、`003_seed_forums.sql`、`004_seed_guest_user.sql`、`005_add_user_bio.sql`、`006_messages_notifications.sql`、`007_follows.sql`、`008_email_verification_codes.sql`

### 11.3 `src/`

- 入口：`main.cpp`
- `auth/`：`JwtUtil.hpp`、`JwtUtil.cpp`、`PasswordHash.hpp`、`PasswordHash.cpp`
- `common/`：`Config.hpp/.cpp`、`ImageUtils.hpp/.cpp`、`Logger.hpp/.cpp`、`MailSender.h/.cpp`、`MinioClient.h/.cpp`、`Response.hpp`、`Time.hpp`
- `controllers/`：`AttachmentController.hpp/.cpp`、`AuthController.hpp/.cpp`、`ChatController.hpp/.cpp`、`ForumController.hpp/.cpp`、`LinkPreviewController.hpp/.cpp`、`ThreadController.hpp/.cpp`、`UserController.hpp/.cpp`、`WsController.hpp/.cpp`
- `db/`：`DatabaseFactory.hpp/.cpp`、`IDatabase.hpp`、`ITransaction.hpp`、`sqlite/SqliteDatabase.hpp/.cpp`、`sqlite/SqliteMigrator.hpp`、`sqlite/SqliteStmt.hpp`、`sqlite/SqliteTransaction.hpp/.cpp`
- `filters/`：`AuthFilter.hpp/.cpp`
- `models/`：`Attachment.hpp`、`Cursor.hpp`、`EmailVerificationCode.hpp`、`Favorite.hpp`、`Forum.hpp`、`Like.hpp`、`RefreshToken.hpp`、`Reply.hpp`、`Report.hpp`、`Thread.hpp`、`User.hpp`
- `realtime/`：`RealtimeHub.hpp`
- `repo/`：`IAttachmentRepository.hpp`、`IEmailVerificationRepository.hpp`、`IFavoriteRepository.hpp`、`IForumRepository.hpp`、`ILikeRepository.hpp`、`IMessagingRepository.hpp`、`IRefreshTokenRepository.hpp`、`IReplyRepository.hpp`、`IThreadRepository.hpp`、`IUserRepository.hpp`
- `repo/sqlite/`：`SqliteAttachmentRepository.hpp/.cpp`、`SqliteEmailVerificationRepository.hpp/.cpp`、`SqliteFavoriteRepository.hpp/.cpp`、`SqliteForumRepository.hpp/.cpp`、`SqliteLikeRepository.hpp/.cpp`、`SqliteMessagingRepository.hpp/.cpp`、`SqliteRefreshTokenRepository.hpp/.cpp`、`SqliteReplyRepository.hpp/.cpp`、`SqliteThreadRepository.hpp/.cpp`、`SqliteUserRepository.hpp/.cpp`
- `service/`：`AttachmentService.hpp/.cpp`、`AuthService.hpp/.cpp`、`ForumService.hpp/.cpp`、`ThreadService.hpp/.cpp`、`UserService.hpp/.cpp`

### 11.4 `www/`

- 根：`index.html`、`favicon.ico`；`vendor/vue.esm-browser.prod.js`
- `assets/images/`：`apple-touch-icon.png`、`favicon-16.png`、`favicon-32.png`、`favicon-48.png`、`favicon-64.png`、`favicon-192.png`、`school-logo.png`
- `assets/css/`：`base.css`、`layout.css`、`components.css`、`pages.css`、`auth.css`、`polish.css`、`effects.css`、`settings.css`、`profile.css`、`calm.css`、`responsive.css`、`dark.css`、`theme.css`
- `assets/js/`：`main.js`、`app.js`
  - `core/`：`fx.js`、`http.js`、`linkify.js`、`markdown.js`、`mention.js`、`ripple.js`、`router.js`、`storage.js`、`store.js`、`theme.js`、`ui.js`、`utils.js`、`ws.js`
  - `services/`：`attachments.js`、`auth.js`、`forums.js`、`messages.js`、`preview.js`、`threads.js`、`user.js`
  - `components/`：`AccountSettings.js`、`BackToTop.js`、`CaptchaBox.js`、`ComposeFab.js`、`CreateForumModal.js`、`DeleteForumModal.js`、`DeleteThreadModal.js`、`ImageLightbox.js`、`InfiniteScroll.js`、`LinkPreview.js`、`LinkText.js`、`MobileNav.js`、`RightSidebar.js`、`SearchBox.js`、`SideBar.js`、`ThreadCard.js`、`ToastStack.js`、`TopBar.js`、`UiIcon.js`
  - `pages/`：`AuthPage.js`、`ForumDetail.js`、`ForumHome.js`、`MessagesPage.js`、`MyActivity.js`、`NotFound.js`、`NotificationsPage.js`、`SearchPage.js`、`ThreadCreate.js`、`ThreadDetail.js`、`UserProfile.js`
