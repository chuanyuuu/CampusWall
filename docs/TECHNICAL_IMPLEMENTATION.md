# CampusWall 技术实现文档

> 面向维护者的逐文件实现说明。对应仓库：`chuanyuuu/CampusWall`，当前分支 `main`。本文以 2026-12-26 的代码状态为准，覆盖后端的认证、版块、帖子、评论、私信、通知、图片/视频上传、个人头像、邮件验证码，以及前端的全部页面/组件/核心模块、SQL 迁移、nginx/MinIO 部署文件。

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
- 帖子图片/视频上传（MinIO）、个人头像上传（MinIO）并在全站显示；手机端通过原生文件输入覆盖层上传。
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
| `ImageUtils.hpp/.cpp` | 媒体校验工具：`kMaxImageBytes=5MB`（头像）、`kMaxPostImageBytes=20MB`、`kMaxVideoBytes=100MB`；`detectImageMime()` 按魔数识别 JPEG/PNG/GIF/WebP，`extensionForMime()`；`detectVideoMime()` 识别 ISO BMFF `ftyp` 视频 brand（MP4/MOV）和 EBML `webm`，`extensionForVideoMime()`；`randomHex(bytes)`（OpenSSL RAND_bytes）；`makeStorageKey(ext)` 生成 UTC `YYYY/MM/<32hex>.<ext>` |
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
| `IReplyRepository.hpp` | 创建、按游标列出（`ReplyListItem`，JOIN users 取用户名/头像）、findById、`softDelete`、`reparentChildren(oldParentId, newParentId, tx)`（删除父评论时将子回复提升到上一级或变根）、按版块/帖子软删除、计数 |
| `ILikeRepository.hpp` | `exists/add/remove/countByTarget` |
| `IFavoriteRepository.hpp` | `exists/add/remove/countByThread` |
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
| `SqliteReplyRepository.hpp/.cpp` | `listByThread` JOIN users 取 username/avatar_key（匿名时清空）；游标按 `(created_at,id)`；`softDelete`；`reparentChildren`：`UPDATE replies SET parent_reply_id=? WHERE parent_reply_id=? AND is_deleted=0`（`bindOptInt64` 支持 NULL）；按版块/帖子软删除；计数 |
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
| `ThreadService.hpp/.cpp` | 新增 `ReplyDeleteResult{replyId,threadId,replyCount}`、`ReplyItemDTO.canDelete`；`deleteReply(operatorId, operatorRole, replyId)`：按 admin(role≥2)/帖子作者/评论真实作者校验权限，事务内 `softDelete(replyId)`、`reparentChildren(replyId, reply.parentReplyId)`、`incrReplyCount(-1)`；`listReplies(..., viewerRole)` 为每条评论计算 `canDelete`（匿名评论按真实 userId）并返回。其他：列表/搜索/用户帖子/点赞/收藏列表 DTO 构造；`buildDTOs` 读取作者用户名、管理员标记、头像 URL、封面（`CDN_BASE_URL + coverKey`）、点赞/收藏状态；详情返回附件、匿名作者处理、`canDelete`；点赞/收藏切换使用事务更新计数；创建帖子事务绑定附件并校验归属/数量(≤9)；评论/楼中楼校验长度、父回复归属、事务插入并递增 replyCount；删除帖子（作者或管理员）级联软删回复/附件并减计数；匿名规则：游客强制匿名，匿名内容 authorId=0/authorName 占位、头像为空 |
| `UserService.hpp/.cpp` | 详情/资料 DTO（`avatarUrl` = `/files/<avatar_key>`）；修改密码（校验原密码、≥6、不同、事务更新并 revoke 该用户 refresh token）；修改用户名（长度、非重名、唯一约束处理）；修改简介（≤200）；上传头像 `updateAvatar(userId,data,minio)`：5MB/魔数校验、`ImageUtils::makeStorageKey`、`MinioClient.uploadObject`、更新 `users.avatar_key`、清理旧头像对象（失败只记警告）、返回 `/files/<key>` |
| `AttachmentService.hpp/.cpp` | 帖子媒体上传 `uploadAttachment`：校验登录、非空；图片≤20MB（JPG/PNG/GIF/WebP）或视频≤100MB（MP4/WebM/MOV），按容器魔数识别而非 Content-Type；`sanitizeFilename`；`sha256Hex`；`createPlaceholder` → `MinioClient.uploadObject` → `markReady`；失败清理 DB/对象；返回 `UploadedAttachmentDTO{id,url,mime,size,filename}`；URL 由 `minio.base_url` 拼接（默认 `/files/`） |

### 5.7 控制器 `src/controllers/`

| 文件 | 路由与实现 |
|---|---|
| `AuthController.hpp/.cpp` | `POST /api/auth/register`（JSON）；`POST /api/auth/send-code`（公开）；`GET /api/auth/config`（公开，返回 `{requireEmailCode}`）；`POST /api/auth/login`；`POST /api/auth/refresh`；`POST /api/auth/logout`。`sendRegisterCode` 映射 `RateLimitError→429+retryAfter`、`MailDeliveryError→503`、参数错误→400。注册接受 `code`（也兼容 `emailCode`）；全部构造 `AuthService(db_, requireEmailCode_)` |
| `ForumController.hpp/.cpp` | `GET /api/forums` 公开；`POST /api/forums` 管理员；`DELETE /api/forums/{id}` 管理员（服务层再校验） |
| `ThreadController.hpp/.cpp` | 帖子列表/搜索/详情/创建/删除、我的帖子/点赞/收藏、用户公开帖子/点赞/收藏、点赞/收藏切换、回复列表/创建、`deleteReply`（`POST /api/replies/delete/{1}` 与别名 `DELETE /api/replies/{1}`，AuthFilter 登录保护，返回 `replyId/threadId/replyCount`）；`buildReplyJson` 输出 `canDelete`，`listReplies` 传入 `viewerRoleOf(req)`。构建 JSON 时包含 `authorAvatarUrl`、`attachments` 的完整 URL（`url_` 或默认 `/files/` + storageKey）、`coverUrl`、匿名与管理员标记；创建帖子会触发对作者/评论对象的通知（通过 `db_.messaging().addNotification`）与实时推送；回复创建通知父评论作者/帖子作者 |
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
| `www/index.html` | 页面骨架、favicon、内联深色主题预读取（`cw.theme2`）、import map（`vue` → `vendor/vue.esm-browser.prod.js`）、按顺序引入 13 个 CSS、`assets/js/main.js` 入口；静态资源带 `?v=20261226-2` 版本参数（用于发布后刷新缓存） |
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
| `threads.js` | 列表/搜索/详情/创建/删除/点赞/收藏/评论列表/评论；`deleteReply(replyId)` 调 `POST /api/replies/delete/{id}`；我的帖子/点赞/收藏；用户公开帖子/点赞/收藏；统一 `cursorParams`、`buildQuery` 和列表解包 |
| `user.js` | `getUserDetail(userId)`（登录，账号设置）、`updateUsername/updateBio/updatePassword`、`uploadAvatar(file)`（raw multipart? 实际 raw 二进制带 `filename` 查询参数）、`getUserProfile(userId)`（公开）、`searchUsers(keyword)`（不重试、公开）、`toggleFollow(userId)` |
| `messages.js` | `listConversations()`、`getConversation(peerId,{limit,before})`、`markConversationRead(peerId)`、`listNotifications(limit)`、`markNotificationsRead()` |
| `preview.js` | `getLinkPreview(url)` |
| `attachments.js` | `uploadAttachment(file)`（同时导出 `uploadImage` 向后兼容别名）：`POST /api/attachments/upload?filename=...`，raw body、contentType=file.type，返回 `{attachmentId,url,mime,size,filename}` |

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
| `ThreadDetail.js` | 评论删除：`replyDeletingId`、`deleteReply(reply)`（确认框 `window.confirm` → `deleteReplyRequest` → 更新 `thread.replyCount` / 清理 replyParent / `loadReplies(true)`）；模板一级评论与楼中楼中仅对 `canDelete===true` 显示 `.reply-delete-btn`，删除中禁用并显示「删除中…」，401 跳登录、其他错误 toast。帖子详情：加载帖子/版块/评论；Markdown 渲染正文并移除附件占位符；附件网格按 mime 分支显示：`video/*` 用 `<video class="attachment-video" controls playsinline preload="metadata">` + 新标签页打开/下载链接，`image/*` 用 `.attachment-image`（懒加载、灯箱），其他显示 `.attachment-file`（filename）；链接预览；点赞/收藏、分享、举报/删除、评论区树形组织与楼中楼、分页加载、@提及、匿名/作者头像；登录跳转；删除弹窗与菜单外部点击关闭 |
| `ThreadCreate.js` | 发帖页：版块/标题/正文/Markdown 工具栏/分栏预览/标签/@；**媒体上传**：`localMedia`、`MAX_MEDIA=4`、`MAX_IMAGE_BYTES=20MB`、`MAX_VIDEO_BYTES=100MB`；`mediaTypeOf()`（MIME 为空时按扩展名）、`mediaKindOf()`、`pickMedia`、`onPickFiles`（图片/视频混合）、`uploadPickedMedia` 调 `uploadAttachment`、图片/视频 blob 预览与「视频」角标、上传中/失败、移除释放 URL、提交前拦截；透明原生 `.compose-media-input` 覆盖「上传图片/视频」按钮（`accept="image/*,video/*" multiple`），移动端直接点 input 触发原生选择器；提交 payload `{forumId,title,content,isAnonymous,attachmentIds}`；未登录禁用上传/可游客发帖；`onBeforeUnmount` 释放对象 URL |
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
| 3 | `components.css` | 搜索框、帖子行、版块行、状态页、表单、帖子详情、评论、附件网格（图片不裁剪保持比例，`img` 最大高 480px）、`.attachment-video-wrap/.attachment-video/.attachment-video-download`（视频全宽、controls、自适应）、`.compose-media-input-wrap/.compose-media-input`（原生 file input 覆盖按钮的移动端选择器）、菜单/弹窗/骨架等 |
| 4 | `pages.css` | 首页 Tab、栏目标题、搜索头、个人页头等页面级布局 |
| 5 | `auth.css` | 登录/注册分栏品牌式页面、验证码行 `.code-row`、发送验证码按钮 `.code-send-btn`、倒计时禁用态、响应式隐藏品牌面板等 |
| 6 | `polish.css` | 精修：头像配色、渐变、卡片细节、按钮效果、徽章等 |
| 7 | `effects.css` | 毛玻璃、阴影、过渡与动效增强层 |
| 8 | `settings.css` | 账号设置卡片、头像上传行 `.avatar-upload-row`/`.avatar-upload-actions`/预览、响应式布局 |
| 9 | `profile.css` | 用户主页 hero、头像、Tab、帖子列表样式 |
| 10 | `calm.css` | 简洁论坛皮肤：纯白细线信息优先（覆盖前层部分修饰） |
| 11 | `responsive.css` | 平板/手机断点；移动底部导航、`compose-fab` 位置调整等 |
| 12 | `dark.css` | `html[data-theme="dark"]` 深色主题颜色覆盖，不改布局 |
| 13 | `theme.css` | Aurora 设计系统（非 auth 页）深色/浅色风格、按钮动画、波纹 `.btn-ripple-host`/`.btn-ripple-clip`、Reveal、过渡、灯箱、粒子与 **fixed 定位保护**；更新 `.img-preview-item img/video` 与 `.media-kind-badge` 媒体缩略图样式 |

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
| `deploy/nginx/campuswall.conf` | nginx 站点：8080 default_server；`upstream campuswall_backend`（127.0.0.1:8081 keepalive 16）与 `campuswall_minio`（9000）；map Upgrade/Connection；`/files/` 用 `limit_except GET HEAD` 只读并 proxy 到 `http://campuswall_minio/campus-wall/`、`Host:127.0.0.1:9000`、Cache-Control 30 天；`= /ws` WebSocket Upgrade、读超时 3600s；`/api/` 与 `/` 反代后端；`client_max_body_size 120m`、记录 access/error log |
| `deploy/systemd/campuswall.service` | 后端本地 systemd：`User/Group=chuanyuuu`，`WorkingDirectory=/home/chuanyuuu/projects/CampusWall`，`ExecStart=/home/.../build/campuswall`，异常退出自动重启 2 秒；`After/Wants minio-campuswall.service` |
| `deploy/systemd/minio-campuswall.service` | MinIO systemd：`minio-user`，`EnvironmentFile=/etc/default/minio-campuswall`，`ExecStart=/usr/local/bin/minio server $MINIO_OPTS $MINIO_VOLUMES`，LimitNOFILE=65536，自动重启 |
| `deploy/minio/minio.env.example` | `/etc/default/minio-campuswall` 模板：`MINIO_ROOT_USER`、`MINIO_ROOT_PASSWORD`、`MINIO_VOLUMES=/var/lib/minio/campus-wall`、`MINIO_OPTS="--address 127.0.0.1:9000 --console-address 127.0.0.1:9001"`；不含真实密钥 |
| `deploy/cloud/install.sh` | 云服务器一键安装脚本：校验 Ubuntu 24.04+ x86_64/glibc ≥2.38；apt 安装 nginx/runtime；下载并 SHA-256 校验 MinIO Community `RELEASE.2025-09-07T16-13-09Z`；从 GitHub Release 下载 `CampusWall-${RELEASE_TAG}-amd64.tar.gz` 并校验 sha256；解压到 `/opt/campuswall`（保持已有 config/DB）；Python 生成/保留 JWT secret 和 MinIO root 凭据并写 `config/config.json`、`/etc/default/minio-campuswall`（600）；写 systemd `minio-campuswall`/`campuswall`（`LD_LIBRARY_PATH=/opt/campuswall/lib`）与 nginx 站点（默认 80，upstream 8081/9000，/files、/ws、/api、/）；启用重启并轮询 `/api/forums` 检查就绪。支持 `PUBLIC_PORT/BACKEND_PORT/MINIO_PORT/MINIO_CONSOLE_PORT/MINIO_BUCKET/INSTALL_DIR/RELEASE_TAG` 环境变量；也支持 `LOCAL_ARCHIVE=/path/xxx.tar.gz` 跳过 GitHub 发行包下载（同目录 `.sha256` 自动校验），以及 `MINIO_BINARY=/path/minio` 在 `/usr/local/bin/minio` 不存在时使用本地/`go install` 编译的二进制 |
| `deploy/cloud/README.md` | 云服务器部署指南：一键 curl 安装命令、参数、服务器要求（Ubuntu 24.04/26.04 x86_64 glibc≥2.38；22.04 不支持预编译包）、安装后初始化管理员/日志/升级/备份/域名 HTTPS/certbot/SSH 隧道访问 MinIO Console/故障排查 |
| `deploy/README.md` | 部署操作记录：安装 nginx、MinIO 社区版下载与校验、数据目录、环境变量、创建 systemd 服务、nginx 站点软链、启动顺序与排障说明；强调本地 `config/config.json` 不上传 |
| `README.md` | 项目总文档（架构、目录、配置、数据库、权限、认证、接口总览/详细说明、前端路由、开发与部署、最小调用流程）；已补充邮箱验证码开关、图片/头像上传、nginx/MinIO/systemd 说明 |
| `LICENSE` | 项目采用 MIT License（SPDX: MIT，Copyright (c) 2026 chuanyuuu）；GitHub 自动识别。README 顶部新增 MIT 徽章链接 |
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

### 8.3 发帖、图片/视频附件与显示

- `ThreadCreate.js` 选择媒体后立即调用 `POST /api/attachments/upload?filename=...`（服务 `uploadAttachment`，保留 `uploadImage` 兼容别名）；请求体为原始文件二进制（`http.js` raw 模式，Content-Type 来自文件类型）。响应 `{attachmentId,url,mime,size,filename}` 保存在 `localMedia`（status=done）。`localMedia` 项含 `{id,kind:'image'|'video',mime,name,dataUrl,url,attachmentId,status,error}`；上传完成时以服务端识别的 `mime` 校正 `kind`。
- **移动端上传修复**：原来仅由 JS `.click()` 触发的 `sr-only` input 改为覆盖在上传按钮上的透明原生 `input[type=file]`（`.compose-media-input-wrap` / `.compose-media-input`，`accept="image/*,video/*"`、`multiple`、`:disabled="!loggedIn || localMedia.length >= 4"`）；实际点击命中 `#compose-media-input`（CDP `elementFromPoint` 验证 `hitId=compose-media-input`），再由 `@change="onPickFiles"` 进入统一处理。桌面/移动端均可使用。手机浏览器/文件管理器 MIME 为空时按扩展名兜底（`mediaTypeOf`：`.jpg/.png/.gif/.webp/.mp4/.m4v/.webm/.mov`）；`mediaKindOf` 分类；不支持的类型提示 JPG/PNG/GIF/WebP 或 MP4/WebM/MOV。
- 选择限制：`MAX_MEDIA=4`（图片与视频合计；后端总绑定上限仍 9）；`MAX_IMAGE_BYTES=20MB`、`MAX_VIDEO_BYTES=100MB`。预览统一使用 blob URL：图片用 `<img>`，视频用 `<video muted playsinline preload="metadata">` + `.media-kind-badge`「视频」角标；移除时 `URL.revokeObjectURL`；提交前拦截 uploading/failed；empty 时按钮禁用。
- 后端 `AttachmentService::uploadAttachment`：登录用户（userId 来自 AuthFilter 属性）；非空；先 `detectImageMime` 识别 JPEG/PNG/GIF/WebP（>20MB 报「单张图片不能超过 20MB」）；否则 `detectVideoMime` 识别 MP4/WebM/MOV（>100MB 报「单个视频不能超过 100MB」）；两者都不是报「仅支持 ...」。视频按 `ftyp` brand（`qt  `→QuickTime；isom/mp41/mp42/avc1 等→MP4；只接受已知视频 brand，拒绝 heic/heif）与 EBML `webm` 文档类型识别；`makeStorageKey` 随机 UTC `YYYY/MM/32hex.ext`；`createPlaceholder` status0 → `MinioClient.uploadObject` → `markReady` status1；失败硬删记录/对象；URL = `minio.base_url`（默认 `/files/`）+ storageKey。
- 发帖 `POST /api/threads` 带 `attachmentIds`；`ThreadService::createThread` 在事务内 `attachments().findForBind(userId, ids)` 校验数量（≤9）、归属、status=1、未绑定，然后创建帖子并 `bindToThread`（→2，绑定 thread_id）；不传附件 ID 也可发帖；游客携带附件 ID 被拒；`ThreadController` 详情返回 `attachments[{id,url,mime,filename,size}]`，列表用首张 `mime_type LIKE 'image/%'` 的附件拼 `coverUrl`（纯视频帖无图片封面）。
- `/files/`：nginx 8080 `location ^~ /files/` 只允许 GET/HEAD，proxy 到 MinIO bucket（保留 Range 支持浏览器视频播放/拖动，缓存 30 天）；Drogon 8081 `AttachmentController::serveFile` 通过 `getObject` 返回原 Content-Type（直接 8081 不做 Range/流式，视频推荐走 8080 nginx）；404/502 映射。
- 详情渲染：`ThreadDetail.js` 对 `video/*` 用 `<video class="attachment-video" controls playsinline preload="metadata" :src="attachment.url">` + `.attachment-video-wrap`（grid-column:1/-1、max-width 720px）和新标签页打开/下载链接；图片仍 `.attachment-image`（`loading=lazy`）；其他为 `.attachment-file`（显示 filename）。图片点击仍走灯箱，视频不参与图片灯箱。
- 上传上限：Drogon `app.client_max_body_size=120M`，nginx `client_max_body_size 120m`，单视频≤100MB、单图≤20MB，头像仍≤5MB；前端 `http.js` 对 413 抛出「文件过大，超出服务器上传限制…」。错误映射：400 invalid_argument、413 请求体过大、401 未登录、502 MinIO 异常；`AttachmentController` 错误文案与 `ThreadController` detail 的 `filename/size` 同步更新。
- 附件显示样式：`components.css` 中 `.attachment-image` 不设固定 `aspect-ratio`，`img` 使用 `width:auto;height:auto;max-width:100%;max-height:480px;object-fit:contain`；新增 `.attachment-video-wrap`（`grid-column:1/-1;max-width:720px`）、`.attachment-video`（宽度 100%、最大高度 480px、`background:#000`、`object-fit:contain`、圆角）、`.attachment-video-download`、`.compose-media-input-wrap`（relative）、`.compose-media-input`（absolute inset 0、宽高 100%、opacity 0、z-index 3）；`theme.css` 增加 `.img-preview-item video` 与 `.media-kind-badge` 样式。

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
- `index.html` 资源版本当前 `?v=20261226-2`；前端修改后若需强制刷新，可用 Ctrl+F5（静态文件由 Drogon 动态读取根目录 `www/`；`cmake --build build` 同时同步到 `build/www/`）。
- 主题切换：`theme.js` 默认深色（`cw.theme2` 可设 light/dark），`dark.css` 覆盖颜色；`TopBar` 月亮/太阳按钮触发圆形扩散动画。

### 8.8 评论删除权限、接口与楼中楼处理

- 权限矩阵（`ThreadService::deleteReply` 内基于真实 `userId` 校验，`operatorRole` 来自 `AuthFilter` 写入的 JWT role）：
  - 管理员 `role >= 2`：可删除任意未删除评论；
  - 帖子作者 `thread.userId == operatorId`：可删除自己帖子下的任意评论（含匿名评论、他人的评论）；
  - 其他登录用户：只能删除自己发布的评论 `reply.userId == operatorId`（自己的匿名评论也可删除）；
  - 未登录由 AuthFilter 返回 401；无权限抛 `没有权限删除该评论`（400）；帖子或评论不存在/已删除抛对应 400。
- 接口：`POST /api/replies/delete/{replyId}`（主）与 `DELETE /api/replies/{replyId}`（别名），均要求 Bearer access token；成功 200 `{message:"删除成功", replyId, threadId, replyCount}`。`ThreadController::deleteReply` 读取 `userId/role`，调用 service。
- 删除语义：**只删除选中的这一条评论**（`replies.is_deleted=1`），不连带删除他人的子回复。事务内把直接子回复的 `parent_reply_id` 更新为被删评论的 `parent_reply_id`（`IReplyRepository::reparentChildren`）：被删的是楼中楼回复时，子回复挂到更上一级；被删的是一级评论时，子回复成为一级评论（`parentReplyId=null`）。`threads.reply_count` 减 1；返回最新 `replyCount`。这样普通用户删除自己的评论不会误删他人的回复，讨论树也不会出现悬空 parent。
- 评论 JSON 权限字段：`buildReplyJson` 增加 `"canDelete": bool`。`ThreadService::listReplies(threadId, viewerId, cursor, limit, viewerRole)` 根据 `viewerRole>=2 || viewerId==thread.userId || viewerId==item.userId` 计算；匿名评论对外 `userId=0`，但 canDelete 仍使用数据库真实作者判断（本人可删自己的匿名评论，不泄露 ID）。
- 前端 `ThreadDetail.js`：`deleteReply(reply)` 先检查 `reply.canDelete`/登录态，`window.confirm('确定删除这条评论吗？')` 后调用 `services/threads.js::deleteReply`；成功 toast「评论已删除」、设置 `thread.value.replyCount = replyCount`、若当前回复目标被删则清空 `replyParent`、`await loadReplies(true)` 重新分组；失败 401 跳登录，其他 toast 错误。`replyDeletingId` 防止重复提交并显示「删除中…」。一级评论与 `reply-child` 楼中楼都只在 `canDelete` 为 true 时显示「删除」按钮。
- 样式：`components.css` 的 `.reply-actions` 增加 `align-items:center;gap:4px`，新增 `.reply-delete-btn{color:var(--danger)}`、hover 浅红背景与 disabled 透明。列表/详情其他功能不变。

---

## 9. 安全设计与运维提醒

- `config/config.json` 包含 JWT secret、MinIO access/secret key（本地生成），被 `.gitignore` 忽略；不要提交到 GitHub。`deploy/` 模板只含占位符。
- 密码为 `SHA-256(salt + password)` 六角十六进制，非 bcrypt/Argon2；生产建议升级慢哈希。
- JWT access token 2h 无状态；改密/登出撤销 refresh token；旧 access 在到期前仍可能有效；对安全要求高可缩短有效期或加黑名单/版本号。
- 当前注册邮箱验证码关闭（`requireEmailCode=false`）；SES 凭据为空；开启前填 `secretId/secretKey/fromEmail/defaultTemplateId`，模板需 `{{code}}`/`{{minutes}}`。
- MinIO bucket 设置为匿名 `s3:GetObject`（图片/头像公开可读，URL 使用 32 位随机对象名）；上传只通过受登录保护的 API，nginx `/files/` 仅 GET/HEAD；不要将 MinIO 管理端口暴露公网（当前仅 127.0.0.1:9000/9001）。
- `LinkPreviewController` 对 URL 做 SSRF 防护（阻止内网/回环/保留地址，协议限制 http/https，限制重定向、超时、响应体），但仍建议在部署层对出站访问做额外防火墙约束。
- 上传校验：发帖媒体按文件头魔数（JPEG/PNG/GIF/WebP 或 MP4/WebM/MOV 的 ftyp/EBML 头），单张图片 ≤20MB、单个视频 ≤100MB，头像 ≤5MB；附件文件名仅元数据，对象键随机；不可上传 SVG/HTML/HEIC 等；`/files/` 仅 GET/HEAD。`client_max_body_size 120m` 与 Drogon `app.client_max_body_size=120M` 一致；视频在内存中完整缓冲后 PUT MinIO，需预留上传大小 2–3 倍内存。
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

已验证范围（2026-12-26）：

- CMake 完整编译通过；前端 JS 模块 `node --check` 语法检查通过。
- 后端测试：注册/登录、邮箱验证码关闭/开启两态（开启时缺 code 拒绝、关闭时无 code 可注册且 send-code 400「邮箱验证码功能已关闭」）；上传/替换头像、旧对象清理、5MB/非图片校验、匿名内容不泄露头像；帖子/评论头像 DTO；附件 5MB/图片魔数/越权绑定拒绝等。
- 无头 Edge 端到端：注册页在关闭状态隐藏邮箱验证码并可注册；开启状态逻辑保留；头像上传后设置预览/顶栏/侧栏/个人主页/帖子列表/帖子详情/评论头像加载成功；帖子图片上传/详情显示经 nginx 与直连 8081 均 200；真实鼠标点击右下角发帖悬浮按钮→进入 `/new`，按钮保持 fixed 可见，无 JS 异常。
- 媒体上传（2026-12-26）：API 隔离副本上传 JPG/PNG/MP4/MOV/WebM 成功并返回 MIME/扩展名/原样 GET、匿名请求 401、非法文件/HEIC/21MB 图片 400、绑定 5 个附件线程详情字段完整；无头 Edge 手机模拟（390×844 iPhone UA）真实点击透明原生 input 打开文件选择器（elementFromPoint hitId=compose-media-input）并依次选图/视频上传，桌面 1280×1000 选 PNG+WebM 上传，两端提交后详情图片 naturalWidth>0、视频 controls/playsinline、videoWidth=320 且实际播放 currentTime>0、无 JS 异常；测试临时 DB 与服务已清理。
- 测试使用独立数据库副本与临时端口，未改动真实 `campus.db`（当前真实库仍为 7 条帖子、5 个用户、未设置头像的历史状态）；所有测试临时服务/文件已清理，正式 `campuswall.service` 已重启运行。

- 评论删除（2026-12-26，隔离副本）：4 个测试用户（owner/commenter/other/admin，admin 角色 2）完成 7 条评论（含楼中楼与匿名）权限矩阵验证；普通用户删他人评论 400 且评论保留；作者删自己评论成功；帖子作者删他人评论并重挂其子回复到上一级成功；管理员删任意评论、其子回复成为一级根评论成功；匿名评论作者删除自己的匿名评论成功；DELETE 别名成功；未登录 401、重复/不存在/无权限均 400；`replyCount` 逐次减 1 与详情一致。无头 Edge（手机 390×844 + 桌面 1280）：普通用户只看到自己的 1 个删除按钮，帖子作者与管理员看到全部一级/展开的楼中楼删除按钮；真实点击删除按钮后列表与计数刷新、无 JS 异常。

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

---

## 12. 全文件实现明细（逐项到方法/字段/选择器）

> 本章逐项列出仓库中**每一个提交文件**（含配置文件模板、部署文件、文档、图片与第三方 vendor）。前面章节已经讲过的系统流程，这里补充每个文件自身的结构、方法、字段、样式职责和关键实现细节。`config/config.json`、`build/`、`campus.db*`、`uploads/` 为被 `.gitignore` 排除的本地运行数据，不属于提交文件，但仍在本节说明生成/使用方式。

### 12.1 根目录、配置、部署与文档

- **`LICENSE`**：MIT License 标准全文，版权声明 `Copyright (c) 2026 chuanyuuu`；根目录 `LICENSE` 会被 GitHub 自动识别为仓库许可证，README 顶部显示 MIT 徽章并链接此文件。
- **`.gitignore`**：分五类规则：构建产物（`build/`、`build-*`、`CMakeFiles/`、`*.o/*.a/*.so/*.exe`、`compile_commands.json`）；数据库与日志（`*.db`、`*.db-wal/shm/journal`、`*.sqlite*`、`logs/`、`*.log`）；敏感配置（`config/config.json`、`.env`、`.env.local`）；前端（`node_modules/`、`dist/`、`.vite/`）；编辑器/系统缓存（`.vscode/`、`.idea/`、`*.swp`、`Thumbs.db`）。`.vscode/c_cpp_properties.json` 为已跟踪文件，忽略规则只影响未跟踪文件；`config/config.example.json` 不在忽略列表内，可正常提交。
- **`.vscode/c_cpp_properties.json`**：VS Code C/C++ IntelliSense 配置：`name: Linux`、`includePath: ["${workspaceFolder}/**"]`、`compilerPath: /usr/bin/gcc`、`intelliSenseMode: linux-gcc-x64`、`cStandard: gnu23`、`cppStandard: gnu++17`。项目真实编译由 CMake 的 `CMAKE_CXX_STANDARD 20` 决定；该文件只是编辑器辅助，C++ 标准设置比 CMake 旧。
- **`CMakeLists.txt`**：`cmake_minimum_required 3.16`、`project(campuswall CXX)`；默认 `CMAKE_BUILD_TYPE=Debug`（用户未指定时）；`GLOB_RECURSE ... CONFIGURE_DEPENDS src/*.cpp` 自动发现全部后端源文件；`find_package(cpp-jwt CONFIG REQUIRED)`、`OpenSSL`、`Drogon`、`CURL`、`Threads`；`SDK_ROOT=/usr/local`，`find_library` 仅在该前缀 `lib/` 下查找 SES 核心库（找不到 `FATAL_ERROR`）；`campuswall` 可执行文件使用 `src` 包含路径 + `SDK_ROOT/include`（SYSTEM）；链接 SQLite3_lib、Drogon、cpp-jwt、OpenSSL SSL/Crypto、CURL、Threads、SES 两库；设置 `BUILD_RPATH/INSTALL_RPATH=${SDK_ROOT}/lib`；`-Wall -Wextra`。三个 `copy_*_assets` 自定义目标每次构建复制 `sql/`、`config/`、`www/` 到构建目录并依赖 `campuswall`。
- **`README.md`**：总说明；开头链接本文档；包含目录结构、架构、依赖、构建、配置（含未配置模板用法）、数据库、权限、认证、接口总览与接口详情、前端路由、开发提示、最小调用流程。当前记录了邮箱验证码由 `custom_config.auth.requireEmailCode=false` 关闭、头像上传/附件上传、MinIO/nginx/systemd 部署等。
- **`config/config.example.json`**：**未配置模板**。结构：`listeners=[{address:"127.0.0.1",port:8081,https:false}]`；`app={number_of_threads:4,client_max_body_size:"120M",document_root:"./www",home_page:"index.html"}`；`custom_config.db.sqlite_path="campus.db"`；`custom_config.jwt={secret:"CHANGE_ME_TO_A_STRONG_RANDOM_STRING",issuer:"campus-wall"}`（`Config.cpp` 会拒绝该占位值，强制用户改）；`custom_config.minio`：endpoint 127.0.0.1:9000、access_key/secret_key 为空、bucket campus-wall、use_https false、base_url `/files/`；`tencentsdk` 的 secretId/secretKey/fromEmail/replyTo 为空、region ap-hongkong、defaultTemplateId 0；`auth.requireEmailCode=false`。复制为 `config/config.json` 后填真实值；本模板不包含真实密钥，会被提交到 GitHub。
- **`docs/TECHNICAL_IMPLEMENTATION.md`**：本文档；第 1–11 节系统架构/流程/安全/验证/索引，第 12 节为本章逐文件明细。文档本身也列在文件清单中。
- **`deploy/README.md`**：MinIO + nginx + 后端 systemd 的部署记录与命令（环境概览表、一键启停、MinIO 社区版下载校验、`/etc/default/minio-campuswall` 说明、nginx 安装软链、核心路由、启动顺序、日志命令、禁用手动重复启动后端提醒）。
- **`deploy/minio/minio.env.example`**：MinIO 服务环境文件模板：`MINIO_ROOT_USER`/`MINIO_ROOT_PASSWORD`/`MINIO_VOLUMES=/var/lib/minio/campus-wall`/`MINIO_OPTS="--address 127.0.0.1:9000 --console-address 127.0.0.1:9001"`；真实 `/etc/default/minio-campuswall` 由部署时写入并 chmod 600，与 `custom_config.minio.access_key/secret_key` 一致。
- **`deploy/nginx/campuswall.conf`**：`upstream campuswall_backend`（127.0.0.1:8081 keepalive 16）、`upstream campuswall_minio`（127.0.0.1:9000 keepalive 8）、`map $http_upgrade $connection_upgrade`；`server listen 8080 default_server`、`client_max_body_size 120m`、access/error 日志；`^~ /files/`：`limit_except GET HEAD {deny all;}` + proxy 到 `/campus-wall/`、Host `127.0.0.1:9000`、缓存 30 天；`= /ws`：WebSocket upgrade、超时 3600s、`proxy_buffering off`；`/api/` 和 `/` 转到后端并带 Host/X-Real-IP/X-Forwarded-For/Proto；`proxy_http_version 1.1`。
- **`deploy/systemd/campuswall.service`**：`After=network.target minio-campuswall.service`、`Wants=minio-campuswall.service`；`Type=simple`、`User=chuanyuuu`、`Group=chuanyuuu`、`WorkingDirectory=/home/chuanyuuu/projects/CampusWall`、`ExecStart=/home/chuanyuuu/projects/CampusWall/build/campuswall`；`Restart=on-failure`、`RestartSec=2`；`WantedBy=multi-user.target`。
- **`deploy/systemd/minio-campuswall.service`**：`User=minio-user`、`Group=minio-user`、`EnvironmentFile=/etc/default/minio-campuswall`、`ExecStart=/usr/local/bin/minio server $MINIO_OPTS $MINIO_VOLUMES`、`Restart=on-failure`、`LimitNOFILE=65536`、`After=network.target`、`WantedBy=multi-user.target`。
- **`deploy/cloud/install.sh`**：云服务器自动化安装脚本（Bash + Python 标准库）；环境变量参数默认 `RELEASE_TAG=v1.0.3`、`INSTALL_DIR=/opt/campuswall`、`PUBLIC_PORT=80`、`BACKEND_PORT=8081`、`MINIO_PORT=9000`、`MINIO_CONSOLE_PORT=9001`、`MINIO_BUCKET=campus-wall`；root/apt/systemd/x86_64/glibc≥2.38 校验；apt 包 nginx/ca-certificates/curl/openssl/python3/libssl-dev/libcurl4-openssl-dev/libsqlite3-dev/libuuid1/zlib1g/libzstd1；安装 MinIO 并校验 SHA-256（`MINIO_BINARY` 可指定本地二进制；若 `/usr/local/bin/minio` 已存在则跳过；`MINIO_URL` 可覆盖为镜像）；下载 release asset 及 `.sha256` 校验后解压（`LOCAL_ARCHIVE` 可跳过下载改用服务器上已上传的发行包；期望包含 `campuswall`、`www`、`config/config.example.json`）；创建 `campuswall`/`minio-user` 系统用户与 `/opt/campuswall/data`；生成/保留 config 与 `/etc/default/minio-campuswall`（root:root 600），并把 `app.client_max_body_size` 设为 `120M`；生成 systemd 两个 unit；生成 nginx 站点（含 `/files/`、`/ws`、`/api`、`/`）并 symlink、移除 default；`systemctl enable` 后顺序重启并等待 `/api/forums`；最后 `ldd` 检查缺库、用 api.ipify 打印访问地址与安全组提醒。
- **`deploy/cloud/README.md`**：云服务器部署文档：一键安装（curl raw script → sudo bash）、可选变量说明、系统要求（Ubuntu 24.04+ x86_64，22.04 的 glibc 2.35 不支持）、安装脚本执行的步骤、安装后的注册/管理员 SQL/日志/升级/配置备份/域名 HTTPS(certbot)/SSH 隧道访问 MinIO Console、服务文件路径和故障排查。
- **`config/config.json`**（本地忽略，不提交）：与模板同结构，含本地 JWT secret、MinIO 随机生成的 access/secret key、`auth.requireEmailCode=false`、腾讯云字段为空；systemd 服务读取此文件；前端/后端运行时行为由它决定。
- **`build/`**（本地忽略）：CMake 构建输出目录，含 `campuswall` 可执行文件及复制后的 `sql/config/www`；`build/campus.db` 是旧测试/构建目录数据，不代表当前真实数据；`build/www` 用于手动从 build 运行或验证构建同步。
- **`campus.db` / `campus.db-shm` / `campus.db-wal` / `uploads/`**（本地忽略）：当前正式 SQLite 数据库（WAL 模式）、SQLite 共享内存/预写日志、旧上传目录（当前附件/头像均在 MinIO，uploads 未使用）。

### 12.2 SQL 迁移文件

- **`sql/sqlite/001_init.sql`**：建 9 张基础表（users/forums/threads/replies/likes/favorites/attachments/refresh_tokens/reports），含主键/自增/UNIQUE/CHECK/外键/CASCADE（无级联删除，靠软删）；`PRAGMA foreign_keys=ON; journal_mode=WAL; synchronous=NORMAL`；users 含 avatar_key/role/status/used_bytes；attachments status 注释 0–3；reports 预留。
- **`sql/sqlite/002_index.sql`**：18 个 `CREATE INDEX IF NOT EXISTS` 索引：`idx_users_username`；`idx_forums_order`（部分索引 is_deleted=0）；`idx_threads_forum_list`（forum_id,is_pinned desc,created_at desc,id desc where is_deleted=0）；`idx_threads_user_list`；`idx_replies_thread`；`idx_replies_parent`；`idx_likes_target`/`idx_likes_user`；`idx_fav_user`/`idx_fav_thread`；附件 `idx_att_user_unbound`、`idx_att_thread`、`idx_att_reply`、`idx_att_orphan`、`idx_att_sha256`；`idx_rt_user`；`idx_reports_pending`。
- **`sql/sqlite/003_seed_forums.sql`**：`INSERT OR IGNORE` 四条版块：校园动态（sort 10, postRoleMin 0）、浔高瓦友墙（20, 0）、浔高GO友墙（30, 0）、公告区（0, 2）；时间戳 `strftime('%s','now')`。
- **`sql/sqlite/004_seed_guest_user.sql`**：插入 `id=0, username='__guest__', password_hash='!', salt='!', email='__guest__@campuswall.local', avatar_key=NULL, role=0, status=2` 的游客账号；用于游客帖子外键与匿名展示，禁止登录。
- **`sql/sqlite/005_add_user_bio.sql`**：仅 `ALTER TABLE users ADD COLUMN bio TEXT;`（旧库补列，新库同样通过迁移添加）。
- **`sql/sqlite/006_messages_notifications.sql`**：`messages`（sender/receiver/content/is_read/created_at + pair/receiver 索引）、`notifications`（user/actor/actor_name/type/thread_id/thread_title/content/is_read/created_at + user/unread 索引）；无外键，业务层控制。
- **`sql/sqlite/007_follows.sql`**：`follows` 复合主键 `(follower_id, followee_id)` + `created_at` + followee 索引，支持关注/粉丝/互关查询。
- **`sql/sqlite/008_email_verification_codes.sql`**：`email_verification_codes(id PK, email, purpose DEFAULT 'register', code_hash, attempts DEFAULT 0, expires_at, used DEFAULT 0, created_at, UNIQUE(email,purpose))` + `idx_email_codes_expiry` 索引；验证码只存哈希。

### 12.3 `src/auth/`

- **`src/auth/JwtUtil.hpp`**：`class JwtUtil`，公开 `struct Claims{int64_t userId; int role;}`；静态 `init(secret,issuer)`、`generateAccessToken(userId,role)`、`generateRefreshToken(userId)`、`verifyAccessToken(token)->optional<Claims>`、`verifyRefreshToken(token)->optional<int64_t>`；私有静态 `secret_`、`issuer_`。
- **`src/auth/JwtUtil.cpp`**：使用 `jwt::jwt_object` + `algorithm("HS256")`；access payload 用字符串保存 userId/role/type，再加 iss/iat/exp（2h）；refresh 只含 userId/type 加 iss/iat/exp（7d）；`verify...` 用 `jwt::decode(token, algorithms({"HS256"}), secret(secret_), issuer(issuer_))`，校验 `type`，转数字返回；所有异常捕获为 `nullopt`。
- **`src/auth/PasswordHash.hpp`**：`PasswordHash` 类声明 `generateSalt/hashPassword/verifyPassword`。
- **`src/auth/PasswordHash.cpp`**：`RAND_bytes(16)` → 十六进制字符串盐；`SHA256(salt+password)` → hex；`verifyPassword` 比较 `hashPassword(password,salt)==hash`；使用 OpenSSL 头 `openssl/rand.h`、`openssl/sha.h`。

### 12.4 `src/common/`

- **`src/common/Config.hpp`**：结构体定义（`DbConfig`、`JwtConfig`、`AuthConfig{bool requireEmailCode=true}`、`MinioConfig`、`campuswall::MailConfig`、`AppConfig{db,jwt,auth,minio,mail}`）及 `AppConfig loadConfig()`；含 `common/MailSender.h`。
- **`src/common/Config.cpp`**：`readString`（类型安全检查字符串字段）、`readTemplateId`（非负数字/数字字符串，`stoull` 校验消耗全部字符）；读取 `custom_config.db`、`jwt`（校验 secret 非空且非占位值）、`auth.requireEmailCode`（仅当为 bool 时读）、`tencentsdk`（默认 region、templateId）、`minio`（6 个字段）；未提供的字段使用结构体默认值；`cfg.isNull()` 抛异常。
- **`src/common/ImageUtils.h`**：`namespace campuswall::image`；常量 `kMaxImageBytes=5*1024*1024`（头像）、`kMaxPostImageBytes=20*1024*1024`（发帖图片）、`kMaxVideoBytes=100*1024*1024`（视频）；声明 `detectImageMime/extensionForMime/detectVideoMime/extensionForVideoMime/randomHex/makeStorageKey`。
- **`src/common/ImageUtils.cpp`**：JPEG 判断 `FF D8 FF`；PNG 8 字节签名；GIF `GIF87a/GIF89a`；WebP `RIFF....WEBP`；MIME→扩展名 jpg/png/gif/webp；`detectVideoMime` 解析 ISO BMFF `ftyp` 的 major/compatible brand（`qt  `→video/quicktime；`isom/mp41/mp42/avc1/...`→video/mp4，不把 `heic/heif` 当视频）及 EBML `1A45DFA3` 前 4096 字节含 `webm` →video/webm；`extensionForVideoMime` → mp4/webm/mov；`randomHex`、`makeStorageKey` 同前。
- **`src/common/Logger.hpp`**：`LogLevel{Debug,Info,Warn,Error,Off}`；`Logger` 单例（`setLevel`、`setFile(path,maxBytes=10MB,maxFiles=5)`、`log(level,file,line,msg)`、`enabled`），私有 `rotateIfNeeded/openFile`；`LoggerStream` 用 `operator<<` 累积到 `ostringstream`，析构提交 `Logger::log`；宏 `LOG_DEBUG/INFO/WARN/ERROR` 捕获文件/行号。
- **`src/common/Logger.cpp`**：`levelName`、`timestamp`（毫秒）与 `shortFile` 辅助；打开的日志文件追加写入（`setFile`）；`rotateIfNeeded` 超过 `maxBytes` 时轮转 `.1~.maxFiles`；`log` 低于级别直接返回，按级别写 stdout（Debug/Info）或 stderr（Warn/Error），有文件则写入并 Error 时 flush；输出格式 `时间 [LEVEL] 文件:行 消息`；注意日志输出与 trantor 日志宏可能重定义（部分包含顺序会告警）。
- **`src/common/MailSender.h`**：`MailConfig`、`MailResult{success,messageId,errorCode,errorMessage,requestId}`；`MailSender` 删除拷贝、私有构造/析构、`Impl` pimpl、`mutable mutex_`；`instance/init/initialized/sendTemplate/sendTemplateAsync` 接口；注释说明 async 回调在工作线程执行。
- **`src/common/MailSender.cpp`**：内部 `trimCopy`、`serializeTemplateData`（JsonCpp object → 紧凑字符串，`emitUTF8`）、`makeError`；`Impl{config,shared_ptr<Credential>,shared_ptr<SesClient>}`；`init` 仅在 secretId+secretKey 均非空时构造 SDK 对象，region 空回退 ap-hongkong，加锁替换；`sendTemplate` 锁内复制 client/config（网络调用不持锁），依次校验 NotInitialized/fromEmail/templateId(默认配置)/subject/recipients(去空白、1..50)，构造 `SendEmailRequest`（from/subject/destination/replyTo 默认 from），`Template.SetTemplateID/SetTemplateData(json)`，调 `client->SendEmail(req)`，成功返回 messageId 并日志，失败映射 SDK Error code/message/requestId；catch std::exception→Exception、catch(...)→UnknownException。`sendTemplateAsync` 构造 lambda 捕获 this、数据拷贝、callback 拷贝，`std::thread(...).detach()`；线程创建失败的 catch 用原始 callback 回调 `ThreadStartFailed`；回调异常被捕获记录。
- **`src/common/MinioClient.h`**：`campuswall::MinioClient`；构造 `MinioClient(const MinioConfig&)`；公开 `ensureBucket(error)`、`uploadObject(key,contentType,data,error)`、`getObject(key,data,contentType,httpStatus,error)`、`deleteObject(key,error)`；私有 `Response{httpStatus,body,error,contentType}`、`signedRequest(method,path,query,payload,contentType,hasPayload)`；字段 `config_/scheme_/host_/region_="us-east-1"`。
- **`src/common/MinioClient.cpp`**：实现细节：endpoint 解析（去 http/https 前缀、去尾斜杠和路径）；`uriEncode`（RFC3986，路径保留 `/`）、`sha256Hex`、`hmacSha256Raw`、`httpDateNow`、`writeCallback`；`curl_global_init` 用 `std::once_flag`；`CURLOPT_CUSTOMREQUEST`、`CURLOPT_POSTFIELDS`、`CURLOPT_NOBODY` for HEAD、超时 5/30s、`NOSIGNAL`；SigV4 canonical headers 按字母排序（content-type 可选、host、x-amz-content-sha256、x-amz-date），派生 `kDate/kRegion/kService/kSigning`，Authorization 头；URL `scheme://host/path?query`；`ensureBucket` HEAD 检查 200/404→PUT 创建、再 PUT `?policy=` JSON（Principal `*`、`s3:GetObject`、`arn:aws:s3:::bucket/*`）；`uploadObject` PUT、404 时 ensureBucket 重试一次，返回错误时记录日志；`getObject` GET 返回 status/body/content-type（`CURLINFO_CONTENT_TYPE`）；`deleteObject` DELETE（404 视为成功）。
- **`src/common/Response.hpp`**：纯头文件 JSON 响应工厂 `Response::json(code,body)`、`ok`、`created`、`unauthorized(401)`、`forbidden(403)`、`notFound(404)`、`conflict(409)`、`internalError(500)`、`badRequest(400)`；错误体 `{code,message}`。
- **`src/common/Time.hpp`**：`timeutil::now()`（秒）、`nowMs()`（毫秒）；`format(ts,fmt="%Y-%m-%d %H:%M:%S")`（本地时区，Windows `localtime_s`/Linux `localtime_r`）；`formatMs(msTs)`（含毫秒的本地时间）；`formatUtc(ts)`（ISO UTC `%Y-%m-%dT%H:%M:%SZ`）。

### 12.5 模型 `src/models/`

- **`src/models/User.hpp`**：`User{id,username,bio,passwordHash,salt,email,avatarKey,role,status,usedBytes,createdAt,updatedAt}`；`UserPublic{id,username,bio,avatarKey,role,createdAt}`。
- **`src/models/Forum.hpp`**：`Forum{id,name,description,sortOrder,postRoleMin,threadCount,postCount,isDeleted,createdAt,updatedAt}`。
- **`src/models/Thread.hpp`**：`Thread` 全字段（forumId/userId/title/content/isAnonymous/isOfficial/isPinned/views/replyCount/likeCount/favoriteCount/isDeleted/时间）；`ThreadListItem`（轻量列表字段+coverKey+isLiked+isFavorited）；`ThreadDetail{thread,renderedContent,liked,favorited,attachments}`。
- **`src/models/Reply.hpp`**：`Reply{id,threadId,userId,parentReplyId(optional),content,isAnonymous,isDeleted,createdAt}`；`ReplyListItem` 增加 `username`、`avatarKey`（匿名时为空）。
- **`src/models/Attachment.hpp`**：`Attachment` 全字段（file metadata、sha256、width/height/durationMs/posterKey、status/isDeleted）；`AttachmentBrief{id,userId,threadId(optional),replyId(optional),status,isDeleted}`；`AttachmentForRender{id,url,mimeType,width,height,durationMs,posterUrl,realFilename}`。
- **`src/models/EmailVerificationCode.hpp`**：`id,email,purpose,codeHash,attempts,expiresAt,used(bool),createdAt`。
- **`src/models/Cursor.hpp`**：`Cursor{createdAt,id}`（分页游标）。
- **`src/models/Like.hpp`**：`Like{id,userId,targetType,targetId,createdAt}`；`enum class LikeTarget{Thread=1,Reply=2}`。
- **`src/models/Favorite.hpp`**：`Favorite{id,userId,threadId,createdAt}`。
- **`src/models/RefreshToken.hpp`**：`RefreshToken{id,userId,tokenHash,deviceInfo,expiresAt,revoked,createdAt}`（只存哈希）。
- **`src/models/Report.hpp`**：`Report{id,reporterId,targetType,targetId,reason,status,handledBy(optional),createdAt,handledAt(optional)}`；`enum ReportTarget{Thread=1,Reply=2,User=3}`、`ReportStatus{Pending=0,Handled=1,Rejected=2}`。

### 12.6 DB 与仓储

- **`src/db/IDatabase.hpp`**：纯虚 `beginTransaction()` 与 10 个仓储访问器：`attachments/users/favorites/likes/forums/refreshTokens/replies/threads/messaging/emailCodes`；包含所有 repo 头。
- **`src/db/ITransaction.hpp`**：`virtual commit()=0; virtual rollback()=0;` 虚析构。
- **`src/db/DatabaseFactory.hpp`**：仅声明 `std::unique_ptr<IDatabase> createDatabase(const DbConfig& dbConfig);`。
- **`src/db/DatabaseFactory.cpp`**：`kMigrationFiles` 顺序 001–008；`migrate(path)` 打开 sqlite3 连接、busy_timeout 5000、逐文件执行迁移并关闭；`createDatabase` 先 migrate 再 `make_unique<SqliteDatabase>`。
- **`src/db/sqlite/SqliteDatabase.hpp`**：继承 IDatabase，声明 ctor/dtor、beginTransaction、10 个仓储 accessor 与 `initPragmas()`；含 `sqlite3* conn_` 与 10 个 `unique_ptr<Sqlite*Repository>` 成员。
- **`src/db/sqlite/SqliteDatabase.cpp`**：`sqlite3_open_v2(..., READWRITE|CREATE)`，失败抛错并关闭；`initPragmas` 执行 WAL/busy_timeout/foreign_keys/synchronous；构造所有仓储（Users/Forums/Threads/Replies/Attachments/Likes/Favorites/RefreshTokens/EmailCodes/Messaging）；异常回滚/清理；析构按顺序 reset 后 `sqlite3_close`。
- **`src/db/sqlite/SqliteMigrator.hpp`**：头部文件内实现迁移逻辑：创建 `schema_migrations(version TEXT PRIMARY KEY, applied_at INTEGER)`；读取 SQL 文件存在性检查；按 `;` 拆语句（忽略空语句）；判断 `PRAGMA` 用 `sqlite3_exec`；其他 `BEGIN/COMMIT` 事务执行；`INSERT OR REPLACE` 记录版本；返回已执行数量（参见代码实现）。
- **`src/db/sqlite/SqliteStmt.hpp`**：header-only `SqliteStmt`：构造 `sqlite3_prepare_v2`，析构 `sqlite3_finalize`；不可拷贝；`bindText/bindInt/bindInt64`（从 1 开始，`SQLITE_TRANSIENT`）、`stepRow/stepDone`、`colText/colInt/colInt64/colOptInt64`、`reset` 等；prepare/step 失败抛 `runtime_error` 带 sqlite 消息。
- **`src/db/sqlite/SqliteTransaction.hpp`**：持有 sqlite3*、构造执行 `BEGIN IMMEDIATE`、`commit()/rollback()`、析构未结束则自动 rollback；不可拷贝。
- **`src/db/sqlite/SqliteTransaction.cpp`**：`sqlite3_exec(BEGIN IMMEDIATE/COMMIT/ROLLBACK)`，失败抛错；状态标记 `finished_`。
- **`src/repo/IUserRepository.hpp`**：方法见 5.4；`searchByUsername` 等。
- **`src/repo/IThreadRepository.hpp`**：`ThreadListQuery{forumId=-1,cursor optional,limit=20}`；写/读/搜索/按版块软删/统计方法。
- **`src/repo/IReplyRepository.hpp`**：`create/findById/listByThread(threadId,cursor,limit)/softDelete/reparentChildren(oldParentId,newParentId,tx)/countByThread/softDeleteByForum/softDeleteByThread`。
- **`src/repo/ILikeRepository.hpp`**：`exists(userId,targetType,targetId)`、`add(...now)`、`remove(...)`、`countByTarget(...)`。
- **`src/repo/IFavoriteRepository.hpp`**：`exists(userId,threadId)`、`add/remove(now)`、`countByThread(threadId)`。
- **`src/repo/IForumRepository.hpp`**：`create/findById/findByName/listAll/update/softDelete/incrThreadCount` 等。
- **`src/repo/IAttachmentRepository.hpp`**：状态机契约（见 5.4）；注释说明 findPending/findForBind/markReady/bindToThread 守卫条件。
- **`src/repo/IRefreshTokenRepository.hpp`**：写（create/revoke/revokeAllByUser/deleteExpired）与读（findByHash/listActiveByUser）；方法多带 ITransaction* 可选参与事务。
- **`src/repo/IEmailVerificationRepository.hpp`**：findByEmail/upsert/incrementAttempts/markUsed/remove/deleteExpired。
- **`src/repo/IMessagingRepository.hpp`**：`MessageItem`（id,senderId,receiverId,content,isRead,createdAt）、`ConversationItem`（peerId,peerName,lastMessage,lastAt,unread）、`NotificationItem`（id,userId,actorId,actorName,type,threadId,threadTitle,content,isRead,createdAt）；12 个私信/通知方法。
- **`src/repo/sqlite/SqliteUserRepository.hpp/.cpp`**：字段 SELECT、mapUser、`findByUsername`/`findByEmail`（email 有索引）、`searchByUsername`（转义 `%`/`_`、LIKE ESCAPE、limit 1..20、status=0/id>0）；`create` 插入全部字段；`updateAvatar/updatePassword/updateBio/updateUserName` 更新并设 updated_at；关注读写 `INSERT OR IGNORE/DELETE`、count。
- **`src/repo/sqlite/SqliteForumRepository.hpp/.cpp`**：listAll 按 sort_order,id 排序过滤 is_deleted；findById/findByName；create/update/softDelete；`incrThreadCount` 在事务中增减线程计数；使用动态列最小映射。
- **`src/repo/sqlite/SqliteThreadRepository.hpp/.cpp`**：`kThreadSelect` 等 SQL 选出帖子、作者名、首张图片附件（`COALESCE((SELECT a.storage_key ... mime_type LIKE 'image/%' ORDER BY a.id LIMIT 1),'')`）、isLiked/isFavorited 子查询；`list(query,viewerId)` 拼 forumId/游标/limit 并排序（pinned desc, created_at desc, id desc）；`listByUser`/`listPublicByUser`/`listLikedByUser`/`listFavoritedByUser`；`search` 标题/内容 LIKE；写操作 insert/incr counters/softDelete/softDeleteByForum；`countByForum`。
- **`src/repo/sqlite/SqliteReplyRepository.hpp/.cpp`**：`listByThread` 的三表 JOIN（users 取 username/avatar_key，匿名时清空）、cursor 条件 `(created_at,id) > (?,?)`、limit；map Reply/ReplyListItem；create/findById/count；`softDelete`；`reparentChildren` 使用 `bindOptInt64` 绑定可空父 ID，`UPDATE replies SET parent_reply_id=? WHERE parent_reply_id=? AND is_deleted=0` 并返回 changes；`softDeleteByThread`/`softDeleteByForum`。
- **`src/repo/sqlite/SqliteAttachmentRepository.hpp/.cpp`**：mapAttachment 17 列；createPlaceholder 插入 status=0；`findBrief` 按状态/归属/是否已绑定/未软删过滤；`findPending`/`findForBind`；markReady（where status=0 and user_id/ids）返回 changes；bindToThread 条件 thread_id/reply_id NULL、status=1、user_id；`findByThread`（status=2, is_deleted=0）；findById；findCoverKey（首张 image/%）；findOrphans（created_at 阈值，未绑定未删除）；hardDelete；softDeleteByForum/Thread（子查询）；所有修改返回 sqlite3_changes。
- **`src/repo/sqlite/SqliteLikeRepository.hpp/.cpp`**：exists/add（`INSERT OR IGNORE`/now）/remove（userId+targetType+targetId）/countByTarget；多态目标 type 1/2。
- **`src/repo/sqlite/SqliteFavoriteRepository.hpp/.cpp`**：exists/add/remove/countByThread；与 like 类似唯一约束和返回 changes。
- **`src/repo/sqlite/SqliteRefreshTokenRepository.hpp/.cpp`**：create 插 token_hash/user/expires/created；revoke 按 hash 设置 revoked=1；revokeAllByUser；deleteExpired；findByHash（map 全字段）；listActiveByUser（revoked=0/expires>now 等）。
- **`src/repo/sqlite/SqliteEmailVerificationRepository.hpp/.cpp`**：kSelect/mapRow；findByEmail+purpose；upsert：`INSERT ... ON CONFLICT(email,purpose) DO UPDATE SET code_hash=excluded..., attempts=0, expires_at=..., used=0, created_at=...`；incrementAttempts；markUsed（where used=0）；remove；deleteExpired。
- **`src/repo/sqlite/SqliteMessagingRepository.hpp/.cpp`**：addMessage/listMessages（双方对话、before id 游标、limit 1..100 默认 30、SQL DESC 后 reverse）；listConversations（CTE pairs + 子查询取最后内容/时间 + 未读数，按最后 id 倒序 limit 50）；markMessagesRead(receiver=?,sender=? and unread)；unreadMessageCount；countUnansweredFrom（统计 sender→receiver 的 id 大于对方最近一次回复 id 的消息数）；addNotification/listNotifications（limit 1..100，默认 30，按 id desc）；markNotificationsRead；unreadNotificationCount。

### 12.7 业务服务

- **`src/service/AuthService.hpp`**：`TokenPair`；`RateLimitError`（携带 retryAfter）；`MailDeliveryError`；`AuthService(db,bool requireEmailCode=true)`；静态常量验证码 300s/60s/5 次；公开 `registerUser/sendRegisterEmailCode/login/refreshToken/logout`；私有 `issueAndSaveRefreshToken/sha256` 与 `requireEmailCode_` 成员。
- **`src/service/AuthService.cpp`**：内部 `utf8Length/trimCopy/isValidEmail/generateEmailCode`（RAND_bytes 4 字节 mod 1e6，`%06u`）、`sha256`（OpenSSL SHA256 → hex）；`issueAndSaveRefreshToken` 设 7 天并写库；`sendRegisterEmailCode` 开关检查→邮箱校验→已注册校验→冷却查询（created_at 未满 60s 抛 RateLimitError，带剩余秒）→生成/保存哈希→MailSender 成功/失败处理（失败按上述删记录/错误映射）→日志；`registerUser` 校验+按开关包裹验证码验证（6 位数、hash 比对、过期/尝试次数/lock、成功后 markUsed），密码盐哈希，创建用户、异常 UNIQUE 映射用户名已注册，user 默认 role0/status0、timestamps；`login` 校验用户名/密码/status；`refreshToken` 校验+撤销交换+重用批量撤销；`logout` revoke hash。
- **`src/service/ForumService.hpp/.cpp`**：见 5.6；额外细节：`utf8Length` 按 UTF-8 首字节计数；创建/删除事务；删除时 `threads().softDeleteByForum`、`replies().softDeleteByForum`、`attachments().softDeleteByForum`、`forums().softDelete`。
- **`src/service/ThreadService.hpp/.cpp`**：全部 DTO 结构字段（含 `authorAvatarUrl`、`ReplyItemDTO.canDelete`、`ReplyDeleteResult`）；新增权限校验/事务删除/重挂子回复的 `deleteReply`（详见 8.8）；`listReplies` 带 `viewerRole` 与真实作者判断；其他方法（详见 5.6）；实现：`listThreads` 查 `threads().list(query,viewerId)`→buildDTOs；按用户/公开/搜索类似；`createThread` 先校验 title/content/forum/权限（role/postRoleMin，游客限制附件），事务创建帖子 + `findForBind`/`bindToThread` + 计数；`getThreadDetail` 读帖+附件+likes/favorites，匿名/作者/管理员/头像/`canDelete`；`toggleLike/Favorite` 事务更新 likes/favorites 和计数；`listReplies` JOIN+头像+匿名；`createReply` 校验长度/父回复和版块，事务 create+replyCount 增量；`deleteThread` 权限与级联软删+计数；buildDTOs 取详情、封面、作者头像/名/管理员、liked/favorited。
- **`src/service/UserService.hpp/.cpp`**：`UserDetailDTO{id,username,avatarUrl,bio,role,createdAt}`；`getUserDetail` 返回头像 URL; `modifyPassword` 校验旧密码/新密码长度/不同、更新 hash+salt 并 revokeAllByUser 事务；`modifyUserName` 长度、非重名、更新；`modifyBio` 200 字限制；`updateAvatar` 校验图片类型/大小、随机 key、MinIO 上传、更新 avatar_key、旧对象删除、返回 `/files/key`；错误处理与日志。
- **`src/service/AttachmentService.hpp/.cpp`**：`UploadedAttachmentDTO{id,url,mimeType,fileSize,filename}`；构造保存 db/minio 配置；`uploadAttachment` 上传流程与失败回滚（见 8.3）；`sanitizeFilename` 取 basename、过滤控制字符、截断 160 字节、默认 `attachment.ext`；`sha256Hex`；`joinUrl` 规整 baseUrl 斜杠。
- **`src/service` 依赖关系**：Service 只使用 `IDatabase` 接口的 Repository；`AuthService` 直接调用 `MailSender`；`AttachmentService`/`UserService` 直接构造 `MinioClient`；`ThreadService` 构造时接收 `const std::string& url` 作为图片 base URL（由 `ThreadController(db_,url)` 传入 main 中的 `appConfig.minio.baseUrl` 局部字符串，生命周期贯穿 app.run）。

### 12.8 控制器与过滤器、实时

- **`src/controllers/AuthController.hpp/.cpp`**：路由 6 条（register/config/send-code/login/refresh/logout）；构造 `(IDatabase&, bool requireEmailCode=true)`，成员 `requireEmailCode_`；`authConfig` 返回布尔；`registerUser` 读 username/password/email/code（`code` 为空回退 `emailCode`）安全取值；`sendRegisterCode` 捕获 RateLimitError→429、MailDeliveryError→503、其余→400；其他 handler 校验 JSON、调 AuthService 并 try/catch 返回 token/错。
- **`src/controllers/ForumController.hpp/.cpp`**：路由 3；list 直接读 `db_.forums().listAll()` 生成 JSON（id/name/description/postRoleMin/threadCount/postCount/sortOrder）；create 读登录属性 userId/JSON name/description/postRoleMin→ForumService；delete 先查版块存在→ForumService::deleteForum(userId,forum.name)。
- **`src/controllers/ThreadController.hpp/.cpp`**：路由 15+（含评论删除 POST `/api/replies/delete/{1}` 与 DELETE `/api/replies/{1}`）；`deleteReply` 读取属性 userId/role、调用 service、返回 200 JSON 或 400 错误；`buildReplyJson` 带 `canDelete`；`getViewerId` 读 `userId` 属性（缺失 0）；`viewerRoleOf` 读 `role` 属性；`buildListJson`（含 authorAvatarUrl、coverUrl、isLiked 等）；`buildReplyJson`（含 authorAvatarUrl）；`detail` 返回帖子字段/attachments URL（`fileBase = url_.empty()? "/files/": url_` 自动补 `/`）/authorAvatarUrl；附件项含 `{id,url,mime,filename,size}`；`create` 解析 forumId/title/content/isAnonymous/attachmentIds→ThreadService→201；`createReply` 创建成功后构造通知给帖子/父评论作者（`pushInboxNotification` 写 DB+RealtimeHub 推 `notification`）；`listReplies`；listMine/likes/favorites/user public 等；like/favorite/delete 调 service。
- **`src/controllers/UserController.hpp/.cpp`**：构造 `(IDatabase&,const MinioConfig&)`，成员 `minio_`；路由详见 5.7；`getUserDetail` 返回头像字段；`getPublicUser` 追加 isFollowing/followsMe/isMutual/followerCount/followingCount；`modifyPassword/UserName/Bio` 解析属性+JSON→UserService；`modifyAvatar` raw body→UserService（400/502 映射）；`searchUsers` 截断去空格、限制 30 字、调 repo 最多 8 个，返回 id/username/avatarUrl（无邮箱/不泄露敏感）；`toggleFollow` 校验自我/目标存在/status 2、插入/删除 follow、返回计数与互关状态。
- **`src/controllers/AttachmentController.hpp/.cpp`**：两条路由 upload/serveFile；`uploadAttachment` 读 `userId` 属性，raw body、filename query、Content-Type；调用 AttachmentService；201 JSON `attachmentId,url,mime,size,filename`；400 invalid_argument、401 未登录、502 其他（含 MinIO 未配置）；`serveFile` 三段 path 安全校验，`MinioClient::getObject`；200 设置 Content-Type/Cache-Control 返回 body；404/502；错误写 `std::cerr`（避免 Logger 宏重定义）。
- **`src/controllers/ChatController.hpp/.cpp`**：`viewerOf(req)` 解析属性；`messageToJson/notificationToJson`；conversations 返回 peerId/peerName/lastMessage/lastAt/unread/isMutual、unreadTotal；history 返回 peer（id/username/关注状态）、messages（limit 默认 30，before 参数）、mutual/unanswered/canSend（mutual 或 unanswered<3）、limit=3；markRead 调 repo 并给对端 RealtimeHub 发 `read_receipt`；listNotifications(limit 默认30)/markNotificationsRead；错误 JSON 500。
- **`src/controllers/WsController.hpp/.cpp`**：继承 `WebSocketController<WsController,false>`、`WS_PATH_ADD("/ws")`；`sendJson/sendError`；`handleNewConnection` 从 query token 或 Bearer 取 token，验证 access，失败发 error 并 forceClose；add RealtimeHub，发 hello（unreadMessages/unreadNotifications）；连接关闭 remove；`handleNewMessage` 仅文本，解析 JSON，分发 ping/pm/read/notifications_read，未知类型 sendError；`handlePrivateMessage` 校验 to/非自己/非空/≤3000/目标存在 status≠2、非互关 3 条限制，写消息、发送方 `pm_sent`、接收方 `pm`+fromName+unread；`handleRead` 标记已读并发 read_ok/read_receipt。
- **`src/controllers/LinkPreviewController.hpp/.cpp`**：header 路由 `/api/link-preview` GET（AuthFilter 公开 GET）；cpp 内辅助函数：HTML 实体解码、URL 解析、`hostIsBlocked`（host 解析/私网 IP 判定）、阻塞地址检查、`curlWrite`、meta 提取、`resolveUrl`、截断 UTF-8 函数、互斥锁 LRU 样式缓存 `cacheGet/cachePut`（>300 清空，TTL 检查）；`preview` 校验 url 长度/协议，先查缓存，再起 detached 线程抓取（curl 超时/重定向/协议/大小限制），解析标题/描述/图片/站点；失败 502 或 400；`queueInLoop` 回 Drogon 线程回调。
- **`src/controllers/` 公共约定**：使用 `Response` 统一 JSON；JSON 字段类型用 `Json::Int64`；异常以 `badRequest/notFound/internalError` 返回；per-controller `CallBack` 类型为 `std::function<void(const drogon::HttpResponsePtr&)>`。
- **`src/filters/AuthFilter.hpp/.cpp`**：`HttpFilter<AuthFilter,false>`；私有 `isPublic/tryParseToken`；`doFilter` 公开路径+guest POST threads 特殊处理（带失效 Authorization 不降级为匿名，否则解析可选 token），非公开路径要求 Bearer 且 `JwtUtil::verifyAccessToken` 成功，属性写入 `userId`/`role` 后 `fccb()`；公开路径包含 auth/*、GET threads/replies/search、link-preview、user-search、forums/categories、users 公开主页、GET /files/。
- **`src/realtime/RealtimeHub.hpp`**：见 5.7：单例静态 local，`add/remove/userIdOf/sendTo`，`mutex_`、`conns_`、`userIds_`；发送时 `Json::StreamWriterBuilder` 序列化，逐个 `conn->send` 捕获异常；支持同一用户多连接。

### 12.9 前端入口与核心模块

- **`www/index.html`**：`<meta charset/viewport/color-scheme/theme-color/description>`；标题；多个 favicon/apple-touch-icon；内联脚本读 `localStorage['cw.theme2']`（非 dark/light 时默认 dark）设置 `html[data-theme]`；13 个 CSS 按 base→layout→components→pages→auth→polish→effects→settings→profile→calm→responsive→dark→theme 引入，全部带 `?v=20261226-2`；`<script type=importmap>` 把 `vue` 指向 `./vendor/vue.esm-browser.prod.js`；body 中 `#app` 含 boot-loader；`<script type=module src=./assets/js/main.js?v=...>`。
- **`www/assets/js/main.js`**：创建 Vue app；注册全部组件（UiIcon, TopBar, MobileNav, ComposeFab, SideBar, RightSidebar, ToastStack, SearchBox, CaptchaBox, ThreadCard, InfiniteScroll, CreateForumModal, DeleteForumModal, DeleteThreadModal, BackToTop, LinkText, LinkPreview, ImageLightbox）；调用 initTheme/initStore/initRouter/initRealtime/initButtonRipple/initRevealObserver/initGlobalImageZoom；async bootstrap 验证本地 access token（无/过期时用 refresh token 换新，失败 clearSession），然后 `app.mount('#app')`。
- **`www/assets/js/app.js`**：App 组件；当前视图 computed 映射 route.path；viewKey=route.path；关闭 drawer 的 route watch；模板 `.app-root.is-auth`/drawer-open、TopBar、transition 页面组件 `:is`/`:key`/`:route`、ComposeFab、BackToTop、MobileNav、ToastStack、ImageLightbox。
- **`www/assets/js/core/http.js`**：`API_BASE`、`ApiError`、`defaultMessage(status)`、`parseBody`、`refreshPromise` 单飞刷新；`refreshSession()` POST `/api/auth/refresh`（带 refresh + Authorization），保存新 token；`request()` 处理 options（method/auth/retry/body/raw/headers/contentType）：到期前刷新、附带 Bearer、raw body 不 JSON 序列化、fetch、401 时刷新并重试一次（保留 headers/raw/contentType）、错误解析 message/status/payload。
- **`www/assets/js/core/storage.js`**：KEYS；`decodeJwt()`（base64url 解码 UTF-8 payload）、`tokenClaims()`、`isExpiring()`（skew 秒）；`readRefreshToken/readUser/buildUser/getSession`；`onAuthChange/notify/clearSession/saveSession/saveTokens`；`updateSessionUsername()`、`updateSessionAvatar()`（合并到 `cw.user` 并 notify）；`getAccessToken/getRefreshToken`。登录记住我决定 refresh/user 存 localStorage 或 sessionStorage；access 始终 sessionStorage。
- **`www/assets/js/core/store.js`**：`appState` reactive；`showToast()`（id 自增、timeout 自动 dismiss）、`dismissToast`；`handleLogout()`（调后端 logout 失败也清本地、toast、回首页）；`initStore()`（onAuthChange 更新 session；hashchange 关闭 sheet）。
- **`www/assets/js/core/router.js`**：`parseLocation()` 去 `#`、拆 path/query、URLSearchParams 解码；`route` reactive；`navigate(path,query)` 使用 URLSearchParams 串 query，相同 hash 时更新 route/scrollTo，否则设置 location.hash；`initRouter` hashchange 更新 route + 滚顶。
- **`www/assets/js/core/ws.js`**：见 5.7/6.2：`rtState`、`wsUrl`（ws/wss 基于 location）、`connectRealtime()` 连接与重连（retryDelay 1s 递增到 15s）、`handleEvent`（hello 更新未读；pm 未读+toast+lastPm；notification 未读+toast；pm_error toast），`send`/`disconnect`/`onRealtime`/`initRealtime`（watch accessToken）；无 token 时 disconnect。
- **`www/assets/js/core/theme.js`**：`resolveTheme()`（localStorage→prefers-color-scheme→dark 默认）；`currentTheme`；`applyTheme()` 改 `data-theme`；`initTheme`；`setTheme` 保存 `cw.theme2`；`toggleTheme(event)` 通过 `document.startViewTransition`（支持时）在点击位置创建圆形 clipPath 动画，否则直接切换。
- **`www/assets/js/core/ui.js`**：`drawerOpen` ref 与 open/close/toggle 三个函数。
- **`www/assets/js/core/utils.js`**：`initialOf(text)` 取首字符大写；`avatarTone(text)` 哈希到 tone 类；`timeAgo(value)`（秒→刚刚/分钟/小时/天/日期）；`formatDateTime(value)`；`roleLabel(role)`（管理员/版主/普通用户）；`displayName(session)`；`debounce(fn,wait=300)`；`stripAttachmentTokens(content)` 去除 `attachment:<id>` 占位。
- **`www/assets/js/core/markdown.js`**：`escapeHtml`、`safeUrl`（拒绝 javascript: 等，只放行 http(s)/mailto/相对/#/data:image）、`renderMarkdown(input)`：先转义；提取/保护代码块；标题/粗体/斜体/删除线/行内代码/引用/列表/链接/图片/自动链接/@提及；返回 HTML。
- **`www/assets/js/core/mention.js`**：`findMentionTrigger(text,cursor)`：从光标向前找 @ 和边界，返回 `{start,query}` 或 null；`insertMention(text,start,cursor,username)` 生成 `@username ` 并返回 `{text,cursor}`；`splitMentions(text)` 返回文本/@提及段数组。
- **`www/assets/js/core/linkify.js`**：`splitLinks(text)` 正则识别 http(s)/www 链接，返回 `{type,text,href}` 段；`firstLink(text)` 返回首个 URL 或空串；`hostOf(url)` 解析域名（try URL，失败用正则）。
- **`www/assets/js/core/ripple.js`**：`initButtonRipple()` 只绑定一次（`window.__cwRippleBound`）；`document.addEventListener('pointerdown', ..., {passive:true})`；非左键/禁用/aria-disabled 跳过；`closest(RIPPLE_SELECTOR)`；按 rect 计算 span 圆心/大小（1.15 倍最大边）；根据 `getComputedStyle(target).position` 决定加 `btn-ripple-host`（static → relative+overflow hidden）或 `btn-ripple-clip`（非 static 只裁剪）；append `<span class="btn-ripple">` 600ms 后 remove。此文件是「发帖悬浮按钮点击消失」修复核心。
- **`www/assets/js/core/fx.js`**：`prefersReducedMotion`；`burstParticles(anchorEl,options)` 创建彩色粒子（fixed、动画后删除）；`openLightbox(img)` 触发/打开灯箱；`initGlobalImageZoom()` 事件委托（点击 `img` 通知灯箱）；`initRevealObserver()` IntersectionObserver 添加 `.is-in` 给 `.reveal`。
- **`www/assets/js/services/auth.js`**：`login`、`register`（POST body）、`logout`（POST refreshToken，auth:true,retry:true）、`sendRegisterEmailCode(email)`、`getAuthConfig()`（GET，auth:false，retry:false）。
- **`www/assets/js/services/forums.js`**：`listForums()`（GET，auth:false/retry:false）；`createForum(payload)`；`deleteForum(forumId)`（DELETE）。
- **`www/assets/js/services/threads.js`**：`buildQuery()`、`threadList/replyList` 解包、`cursorParams`；`listThreads/searchThreads/getThread/createThread/deleteThread/toggleLike/toggleFavorite/listReplies/createReply/deleteReply`（`POST /api/replies/delete/{id}`）/`listMyThreads/listMyLikes/listMyFavorites/listUserThreads/listUserLikes/listUserFavorites`。
- **`www/assets/js/services/user.js`**：见 6.3；重点 `uploadAvatar(file)` 使用 raw body 变体 `request`、`getUserProfile` 公开、`searchUsers` auth:false、`toggleFollow` 空 JSON body。
- **`www/assets/js/services/messages.js`**：`listConversations()`、`getConversation(peerId,{limit,before})` 拼 query、`markConversationRead(peerId)`、`listNotifications(limit)`、`markNotificationsRead()`；全部走 auth request。
- **`www/assets/js/services/preview.js`**：`getLinkPreview(url)` 调 `/api/link-preview?url=...`。
- **`www/assets/js/services/attachments.js`**：`uploadAttachment(file)`（兼容导出 `uploadImage`）用 raw request 提交 `/api/attachments/upload?filename=...`，contentType file.type，返回 JSON。
- **`www/assets/js/components/AccountSettings.js`**：见 6.4/8.4；额外：`loadProfile` 调 `getUserDetail(userId)`；`pickAvatar` 清空 file input 后 click；`onAvatarPick` 检查 MIME 正则和 5MB、设置 uploading/error、`uploadAvatar`→更新 profile.avatarUrl+updateSessionAvatar+toast；`saveUsername` 更新 `updateSessionUsername`，`saveBio`，密码校验 `validatePassword`（旧/新/确认、≥6、不能相同）→`updatePassword`→clearSession→navigate auth；模板包含错误 transition、头像上传卡片、加载/失败状态卡。
- **`www/assets/js/components/TopBar.js`**：见 6.4；额外：`loginHref` 根据当前 route/query 构造 redirect；search debounce 200ms 并发查 threads/users 取最多 4/3；`onDocumentClick` 关闭菜单/搜索，`onSearchKeydown` Esc；`watch session` 菜单关闭；`watch userId → getUserDetail → updateSessionAvatar`（immediate）；模板包含桌面导航/更多菜单/移动汉堡、搜索 dropdown、未读 badge、用户 dropdown 菜单、退出。
- **`www/assets/js/components/SideBar.js`**：见 6.4；额外：`isHome/isHot/isFollowing/isForums/isSearch/isMe/isMessages/isNotifications` 由 route path/query 计算；`loadForums` 用 `listForums` 写 categories；`onForumsChanged` 监听 `cw:forums-changed`；模板导航、分类折叠、我的/社区、热门标签、账号卡片（头像 img 或 initial）。
- **`www/assets/js/components/RightSidebar.js`**：加载 forums/threads/users，`hotThreads` 按分数排序，`stats` 计算帖子/版块数，`activeUsers/suggestUsers` 切分，`onFollow` 调 `toggleFollow` 并本地更新；加载失败静默；模板排行/用户列表/公告/统计。
- **`www/assets/js/components/MobileNav.js`**：`hidden`（auth/new）、`isHome/isForums/isSearch/isMe/isAuth` 计算；固定底部导航项（首页/版块/搜索/我的），active 类与未读 badge；使用 `appState.session` 判断登录。
- **`www/assets/js/components/ComposeFab.js`**：`hidden = route.path === '/auth' || route.path.indexOf('/thread/') === 0 || route.path.indexOf('/messages') === 0 || route.path === '/notifications'`（**不再包含 `/new`**）；`onComposeClick` 在 `/new` 时滚动到 `#compose-title`/`.compose-form`；模板 `<a v-if="!hidden" class="compose-fab" href="#/new" ... @click="onComposeClick"><UiIcon name="plus" :size="26"/></a>`。
- **`www/assets/js/components/BackToTop.js`**：`visible` ref；`onScroll` 判断滚动距离阈值；`toTop` `window.scrollTo({top:0,behavior:'smooth'})`；挂载/卸载监听；模板使用 transition 和 `.back-to-top` 按钮；ripple.js 对其 fixed 定位保护。
- **`www/assets/js/components/ThreadCard.js`**：见 6.4；额外 props：thread/index/forumName/currentUserId 等；state `coverFailed/liked/favorited/likeCount/favCount/likeBusy/favBusy`；watch thread 重置；`requireLogin` 未登录跳 auth；`onLike` 乐观更新后调 toggleLike，失败回滚并 toast；`onFavorite`；`onShare`（Web Share/复制链接）；`authorHref` 匿名/用户0 时为空；`cover` 兼容字段；`previewText`/`hashtags`/`level`/`views` 计算；模板完整帖子行（作者头像、正文、cover、互动按钮、分享菜单）。
- **`www/assets/js/components/CaptchaBox.js`**：canvas 4 位随机验证码，绘制旋转/颜色/干扰线，`refresh`，`validate`；供 AuthPage 登录模式使用；注册模式不使用（邮箱码开关关闭时无验证码字段）。
- **`www/assets/js/components/CreateForumModal.js`**：props open；`form{name,description,postRoleMin}`、`errors`、`submitting`；validate（名称/描述/角色范围）、submit→createForum→toast/emit created/close；watch open 时 reset/focus；Esc 与焦点管理；onBeforeUnmount 清理。
- **`www/assets/js/components/DeleteForumModal.js`**：props open/forum；`currentForum/error/submitting`；confirm→deleteForum→toast/emit deleted/close；Esc 监听/移除。
- **`www/assets/js/components/DeleteThreadModal.js`**：props open/thread；confirm→deleteThread→toast/emit deleted；Esc。
- **`www/assets/js/components/InfiniteScroll.js`**：props hasMore/loading/rootMargin/distance；ref el；IntersectionObserver `check`；`attach/detach` 与 watch；进入范围且 hasMore/不 loading 时 emit `load`。
- **`www/assets/js/components/ImageLightbox.js`**：`open/src/alt/imgEl` refs；`onOpen(event)` 检查 img 打开；`animateIn`（View Transitions/普通）；`close` 取消失/移除 body class；`onKey` Esc；监听全局自定义事件 `cw:open-lightbox`；模板 transition/fixed backdrop/img/close。
- **`www/assets/js/components/LinkPreview.js`**：`preview/imgFailed` refs；`host` computed；`load` watch url 立即执行→`getLinkPreview(url)`→赋值 preview 或失败清空；模板显示 host/标题/描述/缩略图（`@error=imgFailed=true`）。
- **`www/assets/js/components/LinkText.js`**：`parts` computed 用 splitLinks+splitMentions；`openMention(name)` 调 `searchUsers(name)` 精确匹配（忽略大小写），找到 navigate `#/user/id`，否则 toast；模板渲染普通文本/链接/`@` 按钮。
- **`www/assets/js/components/SearchBox.js`**：props `modelValue/placeholder`，emits `update:modelValue/submit`；`onInput/clear/onEnter`；模板 label.search-box + UiIcon + input + clear 按钮。当前 TopBar 自带搜索实现，此组件为可复用搜索框。
- **`www/assets/js/components/ToastStack.js`**：`appState.toasts` v-for 渲染 `.toast`，根据 type 选择 UiIcon（check/alert/sparkles）与 `toast--type` 类；`aria-live=polite`；transition-group。
- **`www/assets/js/components/UiIcon.js`**：`ICONS` 对象（70+ SVG path，界面全站内联图标集合）；`UiIcon` props name/size；`computed` 选 svg，`v-html` 渲染。
- **所有组件通用**：`name`、`props`（多为 `route`/数据对象）、Vue `setup` 返回 refs/methods；模板内用全局注册的 `UiIcon`。

### 12.10 前端页面

- **`www/assets/js/pages/AuthPage.js`**：见 6.5/8.1；主要 state：mode/form/errors/loading/showPassword/formShake/captchaRef/session/codeSending/codeCooldown/emailCodeRequired/codeButtonText/bgSrc/bgReady/bgFailed；钩子 `loadBackground/loadAuthConfig/clearError(s)/triggerShake/validateField/validateAll/refreshCaptcha/stopCodeCooldown/startCodeCooldown/sendCode/switchMode/safeRedirect/submit/loadAuthConfig`；模板分栏品牌背景、登录/注册 tabs、用户名/密码+(确认密码)+邮箱+(邮箱验证码及发送按钮，v-if emailCodeRequired)+登录图形验证码（v-if mode login）、记住我、提交；`index.html` 版本 -7。
- **`www/assets/js/pages/ForumHome.js`**：state forums/threads/loading/error/loadingMore/hasMore/showCreateForum/deleteTarget/newHintCount 等；computed activeTab/forumNames/displayThreads/hotThreads/greeting/hourLine/todayText/showNewHint/newHintText；方法 scrollHot/checkNewThreads/refreshNewThreads/loadForums/loadThreads/isAdminOnly/openCreateForum/handleForumCreated/askDeleteForum/handleForumDeleted；无限滚动加载（cursor 使用最后帖 createdAt/id）；关注/热门/最新分别调 listThreads；模板欢迎区/热门轮播/feed tabs/新帖提示/版块卡片与创建删除弹窗/帖子列表。
- **`www/assets/js/pages/ForumDetail.js`**：`forumId` 从 route.path 解析；forum/threads/loading/error/loadingMore/hasMore/adminOnly/canPost/session；newHint 检查；`loadForum/loadThreads/load`；mounted/visibilitychange/hashchange/卸载清理；模板版块 hero、发帖按钮（canPost 否则仅管理员提示/登录入口）、帖子列表、新帖提示、创建/删除弹窗？
- **`www/assets/js/pages/ThreadDetail.js`**：见 6.5/8.8；新增 `deleteReply as deleteReplyRequest` 导入、`replyDeletingId` ref、`deleteReply(reply)`（确认、调用服务、更新 thread.replyCount、清 replyParent、reloadReplies、错误 toast/401 跳登录），并在 return 暴露；模板一级评论与楼中楼 `.reply-actions` 末尾按 `canDelete` 渲染 `.reply-delete-btn`（删除中禁用，占位文字「删除中…」）；`window.confirm` 确认。原 state/方法同名；模板附件区分：`String(attachment.mime).startsWith(video/)` → `.attachment-video-wrap` 内 `<video class="attachment-video" controls playsinline preload="metadata">` + `.attachment-video-download` 新标签打开/下载；`image/` → `.attachment-image` `<img loading=lazy>`；其他 → `.attachment-file` 显示 `attachment.filename || 附件 id`。
- **`www/assets/js/pages/ThreadCreate.js`**：见 6.5/8.3；state forums/form/errors/submitting/mdMode/mdCollapsed/mdTextarea/fileInput/localMedia/selectedTags/tagOptions/mention*/mediaSeq；常量 MAX_MEDIA/MAX_IMAGE_BYTES/MAX_VIDEO_BYTES 与正则；方法 mediaTypeOf/mediaKindOf/toggleTag/applyEdit/prefixLine/pickMedia/uploadPickedMedia/onPickFiles/removeLocalMedia/insertImageUrl/...；`onBeforeUnmount` revoke blob URLs；模板：媒体选择由 `.compose-media-input-wrap` 内透明 `input#compose-media-input`（accept=image/*,video/*, multiple，disabled `!loggedIn || localMedia.length>=4`）覆盖「上传图片/视频」按钮，`@change=onPickFiles`；工具栏按钮调用 pickMedia；两处预览循环按 `media.kind==video` 显示 `<video muted playsinline preload=metadata>` + `.media-kind-badge`，否则 `<img>`；状态「上传中/失败」覆盖层、移除按钮、提示文字和 `attachmentIds` 由本地 `localMedia` 过滤。
- **`www/assets/js/pages/UserProfile.js`**：state profile/threads/forums/load errors/followBusy；computed userId/tab/meta/isSelf/loggedIn/followLabel/forumNames；`loadProfile`（getUserProfile）、`loadThreads`（listUserThreads/Likes/Favorites without cursor and hasMore）、`onToggleFollow`（未登录去 auth redirect）；mounted watch tab；模板用户 hero（头像 img 或首字母、名字/管理员 badge/角色 badge、关注数/粉丝数/简介）、编辑/关注/私信入口、tabs、帖子列表/空态/无限滚动。
- **`www/assets/js/pages/MyActivity.js`**：TAB_META 三组；props route；computed tab/meta/pageTitle/pageSub/session/loginHref/forumNames；load(reset) 拉 my threads/likes/favorites（settings 跳过）；mounted/watch tab；模板 tab nav、帖子列表/加载/空态、登录提示；`tab==='settings'` 渲染 AccountSettings。 
- **`www/assets/js/pages/SearchPage.js`**：keyword/searchType/threads/users/loading/errors/hasMore/searched 等；computed forumNames；runSearch/runUserSearch/scheduleSearch/setType/submit/useSuggestion；watch route.query.type/q/keyword；mounted；模板搜索头/关键词输入/类型切换（帖子/用户）/结果列表/空态/热门标签建议。
- **`www/assets/js/pages/MessagesPage.js`**：见 6.5；state peerId/conversations/messages/peer/draft/sending/canSend/unanswered；loadConversations/loadConversation/markReadNow/send（WS pm）/onRealtime 处理事件/scrollToBottom/watch peerId/loggedIn/mounted/卸载；模板会话列表、聊天区消息气泡、输入框（Enter 发送）、未读/互关限制提示、空态。
- **`www/assets/js/pages/NotificationsPage.js`**：state items/loading/error；`kindText/kindIcon` 根据 like/favorite/comment；`load()` 登录则 listNotifications；mounted；模板通知卡列表（头像占位/类型/线程标题/时间/未读点）、空态/未登录提示。
- **`www/assets/js/pages/NotFound.js`**：简单 props route，模板 state-card 空态“页面走丢了”与回论坛链接。
- **所有页面共同**：通过 props.route 接受当前 `{path,query}`；使用 `appState.session` 判断登录；操作错误 `showToast` 或页面 `.form-alert`；列表页用 `InfiniteScroll` 的 `load` 事件做 cursor 分页。

### 12.11 前端 CSS 文件（细节）

- **`www/assets/css/base.css`**：`:root` 颜色/字体/圆角/阴影变量；reset（box-sizing/margin/padding/body/scrollbar）；`a`/input 基础；`.ui-icon`；`.avatar`/`.avatar-lg` + `.avatar-img` 图片铺满（`overflow:hidden`、object-fit cover）；通用 `.btn`/`.ghost-btn`/`.icon-btn`/`.input`/`.textarea`/`.select`；`.badge`/`.form-field`/`.field-error`/`.form-alert`/`.spinner`；`.skeleton`；过渡 `.page-enter/leave` 基本版；响应式小工具。
- **`www/assets/css/layout.css`**：`.page-shell`/`.layout`/`.center-column`/左右侧栏宽度与 sticky；`.topbar`、`.brand`、导航、搜索盒、用户 chip、`.user-dropdown`；`.x-nav`/`.x-account`/分类；移动底栏 `.bottom-nav`；`compose-fab` 固定右下（56px、z-index 46、圆角、阴影）；`.toast-stack`（固定右上/动画）等。
- **`www/assets/css/components.css`**：`.search-box`、帖子/版块/表单/回复/评论固定 dock 等既往样式；附件 `.attachment-grid`（auto-fill minmax 160px）+ `.attachment-image`（无固定 aspect-ratio、fit-content）、`.attachment-video-wrap`（grid-column:1/-1、max-width 720px）、`.attachment-video`（width 100%、max-height 480px、background #000、object-fit contain、圆角边框）、`.attachment-video-download`；媒体选择 `.compose-media-input-wrap`（relative inline-flex）、`.compose-media-input`（absolute inset 0、宽高 100%、opacity 0、z-index 3、cursor pointer、禁止态默认指针）。
- **`www/assets/css/pages.css`**：首页 feed tabs、section head、搜索 header、个人主页 hero 布局的基础样式（`.welcome-*` 等部分在 theme 中覆盖）。
- **`www/assets/css/auth.css`**：登录/注册整页布局：`.auth-page` 背景/光晕；`.auth-layout` 双栏卡片（左侧 `.auth-brand` 品牌渐变+校徽+水印+卖点，右侧 `.auth-panel` 表单）；`.auth-tabs` 滑块 `.auth-tab-indicator`；表单 `.auth-form`、输入框高度 (46px)、`.input-wrap`/`.input-icon`；`.captcha-row`/`.captcha-canvas`；`.submit-btn` 渐变；`.auth-footer-note`；`.code-row`（flex gap 10）`.code-send-btn`（高 46、min-width 118、边框/浅蓝底/禁用透明、`@media max-width 420` 缩小）；`.password-toggle`、`.remember-row` 等；@media ≤900 单栏布局。
- **`www/assets/css/polish.css`**：视觉精修覆盖：头像 tone 色板、欢迎区渐变/光晕、卡片阴影、版块横幅、按钮悬停/边缘、输入/表格细化、徽章渐变；`.compose-fab` 渐变与 hover 浮起、`.submit-btn` 渐变等（部分会被后续 theme/calm 覆盖）。
- **`www/assets/css/effects.css`**：毛玻璃/模糊、动画：`fade-up`、`.reveal` 过渡、页面过渡增强、hover 位移、弹窗 backdrop blur 等；包含 `.modal-layer` 基础；其它过渡曲线变量。
- **`www/assets/css/settings.css`**：`.account-settings`/`.settings-stack`/`.settings-state`；`.settings-profile` 卡（flex + 渐变）；`.settings-avatar` 60px；`.settings-card` 边框/内边距/标题/说明；`.settings-form` 字段/输入框/按钮动作；新增 **头像上传**：`.avatar-upload-row`（flex wrap gap16）、`.avatar-upload-actions`（flex column，按钮 min-width 120）、`.avatar-upload-preview`（flex none）；@media ≤560 调整间距/头像/按钮宽度。
- **`www/assets/css/profile.css`**：用户主页 `.user-hero`/`.user-cover`/`.user-hero-body`/`.user-hero-avatar`（60px 圆头像、边环）；`.post-avatar-link:hover` 效果；`.thread-avatar-link`/`.reply-avatar-link` 悬停；关注按钮；用户 tab/活动列表；响应式。
- **`www/assets/css/calm.css`**：简洁皮肤覆盖层：白底、去渐变/毛玻璃/阴影，收紧字号/间距；feed tab、帖子、版块、回复头像无阴影；`.user-hero-avatar` 60px；`.settings-avatar` 52px；覆盖 `compose-fab` 纯蓝/无动画等。加载在 responsive 前，因此可在手机上再被 responsive 修正。
- **`www/assets/css/responsive.css`**：断点（约 820px/560px 等）；移动端显示 `.bottom-nav` 并隐藏左/右侧栏；`.compose-fab` 位置 right 16/bottom calc(70px + safe-area)；`.post-avatar` 38px；`.detail-topbar` 等边距；forum/user hero 字号；mobile drawer 等；也有 grid 调整。
- **`www/assets/css/dark.css`**：`html[data-theme="dark"]` 下重定义 CSS 变量（背景/墨色/分隔线/soft/hover 等）与特定组件浅色覆盖（卡片/输入/边框/头像 border）；只改颜色不改布局；最后加载保证优先级。
- **`www/assets/css/theme.css`**：Aurora 设计系统（深色默认）作用于 `.app-root:not(.is-auth)`：全局变量/卡片/顶栏/侧栏/导航/帖子/输入聚焦/标签/按钮动效（含 hover 缩放、ripple）；`.page-enter/leave`、`.reveal`、lightbox、点赞粒子、sidebar drawer；波纹与 fixed 定位保护规则；本轮为 `.app-root:not(.is-auth) .img-preview-item img/.img-preview-item video` 添加统一铺满/黑底样式，并新增 `.media-kind-badge`（视频角标）。

- **评论删除新增样式（components.css）**：`.reply-actions` 支持两个按钮对齐与 gap；`.reply-delete-btn` 使用 `var(--danger)`、hover `rgba(244,33,46,.1)` 背景、`:disabled` opacity .55；楼中楼 `.reply-child .reply-actions .text-btn` 12.5px 字号沿用。

### 12.12 静态资源、模板与不提交文件

- **`www/favicon.ico`**：站点 ICO 图标，供 `/favicon.ico` 请求；`index.html` 同时引用多种 PNG favicon。
- **`www/assets/images/apple-touch-icon.png`**：180×180 左右 Apple touch 图标；`favicon-16.png`/`favicon-32.png`/`favicon-48.png`/`favicon-64.png`/`favicon-192.png`：对应尺寸 PNG 图标；`school-logo.png`：校徽（顶部栏品牌、登录品牌区水印、登录页背景徽章）。
- **`www/vendor/vue.esm-browser.prod.js`**：Vue v3.5.48 官方 ESM browser production 单文件（注释头 `vue v3.5.48`，MIT license），约 65KB/1 个压缩长行（`wc -l` 14）；通过 import map 以裸标识符 `vue` 使用。
- **`www/assets/js/components/UiIcon.js`**：头文件说明见组件表；当前图标集合包含 home/compass/flame/bell/message/user/users/search/image/upload/lock/mail/comment/heart/bookmark/share/edit/plus/… 等名称（具体见 `ICONS` 对象）。
- **`www/assets/css/*.css`** 文件清单如上 13 个，全部由 `index.html` 最新 `?v=20261226-2` 加载；构建复制到 `build/www/assets/css/`。
- **`www/assets/js/*.js`** 全部 ESM（无构建、无 import alias，除 vue 由 import map 映射）。
- **`config/config.example.json`**：见 12.1（新增未配置模板，GitHub 可见，无真实密钥）。
- **本地未提交运行文件**：`config/config.json`、`build/campus.db`、`build/campus.db-*`、根 `campus.db*`、`build/www` 的旧副本等；不要手动编辑 build 下的副本，根目录服务读取的是根目录数据。

### 12.13 新旧行为与接口字段对照（快速检查表）

| 主题 | 关键文件 | 当前行为 |
|---|---|---|
| 邮箱验证码 | `AuthPage.js`, `AuthService.*`, `AuthController.*`, `Config.*`, `config/config.example.json` | `auth.requireEmailCode=false`；注册不要求 code，前端隐藏输入/发送按钮；`GET /api/auth/config` 返回 false；`send-code` 返回 400「邮箱验证码功能已关闭」；切 true 恢复全部校验 |
| 附件上传 | `AttachmentService.*`, `AttachmentController.*`, `ImageUtils.*`, `MinioClient.*`, `ThreadCreate.js`, `services/attachments.js`, `components.css`, `theme.css` | 登录用户 raw body 上传图片/视频；图片 ≤20MB、视频 ≤100MB，按魔数识别 JPG/PNG/GIF/WebP/MP4/WebM/MOV；返回 `attachmentId`；发帖 `attachmentIds` 绑定；详情 `attachments[].url`、`mime`、`filename`、`size`；前端透明原生 input 适配手机端 |
| 附件显示 | `ThreadController.cpp`, `AttachmentController::serveFile`, `MinioClient::getObject`, `components.css`, `ThreadDetail.js`, nginx `/files/` | nginx 8080 与 Drogon 8081 均可访问 `/files/YYYY/MM/key.ext`；图片不裁剪保持比例；视频 `<video controls playsinline preload=metadata>`，nginx 提供 Range/流式，另附新标签页打开/下载链接 |
| 评论删除 | `ThreadService.*`, `ThreadController.*`, `IReplyRepository.*`, `SqliteReplyRepository.*`, `ThreadDetail.js`, `services/threads.js`, `components.css` | 管理员可删任意；帖子作者可删自己帖子下任意；其他登录用户只能删自己的（匿名按真实作者）；`canDelete` 字段控制 UI；单条软删并把子回复提升到上一级；`POST /api/replies/delete/{id}`（别名 DELETE `/api/replies/{id}`）；`replyCount` 返回最新值 |
| 头像 | `UserController.cpp`, `UserService.*`, `AccountSettings.js`, `TopBar.js`, `SideBar.js`, `ThreadCard.js`, `ThreadDetail.js`, `UserProfile.js` | 账号设置上传→MinIO→`users.avatar_key`；user detail/public、threads/replies 返回 `avatarUrl`/`authorAvatarUrl`；匿名置空；各头像区显示图片或首字母 |
| 发帖 FAB | `ComposeFab.js`, `ripple.js`, `theme.css` | `/new` 不再隐藏 FAB；fixed 定位不被 ripple 布局类覆盖；点击正常进 `/new`，再次点击滚回表单顶部 |
| 部署 | `deploy/*`, `CMakeLists.txt`, `src/main.cpp` | nginx 8080 → 后端 8081；MinIO 9000；systemd `campuswall`/`minio-campuswall`/`nginx` 已 enabled/active；`config/config.example.json` 供新环境使用 |

---

> 文档结束。若需把邮箱验证码重新打开：将 `config/config.json` 的 `custom_config.auth.requireEmailCode` 改为 `true`，补齐 `tencentsdk` 的 `secretId/secretKey/fromEmail/defaultTemplateId`（模板变量需有 `{{code}}`、`{{minutes}}`），执行 `cmake --build build` 并 `sudo systemctl restart campuswall`。若需恢复默认未配置状态，可参考 `config/config.example.json`。

### 12.14 精确文件路径清单（与提交文件一一对应）

```text
.gitignore
.vscode/c_cpp_properties.json
CMakeLists.txt
LICENSE
README.md
config/config.example.json
deploy/README.md
deploy/cloud/README.md
deploy/cloud/install.sh
deploy/minio/minio.env.example
deploy/nginx/campuswall.conf
deploy/systemd/campuswall.service
deploy/systemd/minio-campuswall.service
docs/TECHNICAL_IMPLEMENTATION.md
sql/sqlite/001_init.sql
sql/sqlite/002_index.sql
sql/sqlite/003_seed_forums.sql
sql/sqlite/004_seed_guest_user.sql
sql/sqlite/005_add_user_bio.sql
sql/sqlite/006_messages_notifications.sql
sql/sqlite/007_follows.sql
sql/sqlite/008_email_verification_codes.sql
src/auth/JwtUtil.cpp
src/auth/JwtUtil.hpp
src/auth/PasswordHash.cpp
src/auth/PasswordHash.hpp
src/common/Config.cpp
src/common/Config.hpp
src/common/ImageUtils.cpp
src/common/ImageUtils.h
src/common/Logger.cpp
src/common/Logger.hpp
src/common/MailSender.cpp
src/common/MailSender.h
src/common/MinioClient.cpp
src/common/MinioClient.h
src/common/Response.hpp
src/common/Time.hpp
src/controllers/AttachmentController.cpp
src/controllers/AttachmentController.hpp
src/controllers/AuthController.cpp
src/controllers/AuthController.hpp
src/controllers/ChatController.cpp
src/controllers/ChatController.hpp
src/controllers/ForumController.cpp
src/controllers/ForumController.hpp
src/controllers/LinkPreviewController.cpp
src/controllers/LinkPreviewController.hpp
src/controllers/ThreadController.cpp
src/controllers/ThreadController.hpp
src/controllers/UserController.cpp
src/controllers/UserController.hpp
src/controllers/WsController.cpp
src/controllers/WsController.hpp
src/db/DatabaseFactory.cpp
src/db/DatabaseFactory.hpp
src/db/IDatabase.hpp
src/db/ITransaction.hpp
src/db/sqlite/SqliteDatabase.cpp
src/db/sqlite/SqliteDatabase.hpp
src/db/sqlite/SqliteMigrator.hpp
src/db/sqlite/SqliteStmt.hpp
src/db/sqlite/SqliteTransaction.cpp
src/db/sqlite/SqliteTransaction.hpp
src/filters/AuthFilter.cpp
src/filters/AuthFilter.hpp
src/main.cpp
src/models/Attachment.hpp
src/models/Cursor.hpp
src/models/EmailVerificationCode.hpp
src/models/Favorite.hpp
src/models/Forum.hpp
src/models/Like.hpp
src/models/RefreshToken.hpp
src/models/Reply.hpp
src/models/Report.hpp
src/models/Thread.hpp
src/models/User.hpp
src/realtime/RealtimeHub.hpp
src/repo/IAttachmentRepository.hpp
src/repo/IEmailVerificationRepository.hpp
src/repo/IFavoriteRepository.hpp
src/repo/IForumRepository.hpp
src/repo/ILikeRepository.hpp
src/repo/IMessagingRepository.hpp
src/repo/IRefreshTokenRepository.hpp
src/repo/IReplyRepository.hpp
src/repo/IThreadRepository.hpp
src/repo/IUserRepository.hpp
src/repo/sqlite/SqliteAttachmentRepository.cpp
src/repo/sqlite/SqliteAttachmentRepository.hpp
src/repo/sqlite/SqliteEmailVerificationRepository.cpp
src/repo/sqlite/SqliteEmailVerificationRepository.hpp
src/repo/sqlite/SqliteFavoriteRepository.cpp
src/repo/sqlite/SqliteFavoriteRepository.hpp
src/repo/sqlite/SqliteForumRepository.cpp
src/repo/sqlite/SqliteForumRepository.hpp
src/repo/sqlite/SqliteLikeRepository.cpp
src/repo/sqlite/SqliteLikeRepository.hpp
src/repo/sqlite/SqliteMessagingRepository.cpp
src/repo/sqlite/SqliteMessagingRepository.hpp
src/repo/sqlite/SqliteRefreshTokenRepository.cpp
src/repo/sqlite/SqliteRefreshTokenRepository.hpp
src/repo/sqlite/SqliteReplyRepository.cpp
src/repo/sqlite/SqliteReplyRepository.hpp
src/repo/sqlite/SqliteThreadRepository.cpp
src/repo/sqlite/SqliteThreadRepository.hpp
src/repo/sqlite/SqliteUserRepository.cpp
src/repo/sqlite/SqliteUserRepository.hpp
src/service/AttachmentService.cpp
src/service/AttachmentService.hpp
src/service/AuthService.cpp
src/service/AuthService.hpp
src/service/ForumService.cpp
src/service/ForumService.hpp
src/service/ThreadService.cpp
src/service/ThreadService.hpp
src/service/UserService.cpp
src/service/UserService.hpp
www/assets/css/auth.css
www/assets/css/base.css
www/assets/css/calm.css
www/assets/css/components.css
www/assets/css/dark.css
www/assets/css/effects.css
www/assets/css/layout.css
www/assets/css/pages.css
www/assets/css/polish.css
www/assets/css/profile.css
www/assets/css/responsive.css
www/assets/css/settings.css
www/assets/css/theme.css
www/assets/images/apple-touch-icon.png
www/assets/images/favicon-16.png
www/assets/images/favicon-192.png
www/assets/images/favicon-32.png
www/assets/images/favicon-48.png
www/assets/images/favicon-64.png
www/assets/images/school-logo.png
www/assets/js/app.js
www/assets/js/components/AccountSettings.js
www/assets/js/components/BackToTop.js
www/assets/js/components/CaptchaBox.js
www/assets/js/components/ComposeFab.js
www/assets/js/components/CreateForumModal.js
www/assets/js/components/DeleteForumModal.js
www/assets/js/components/DeleteThreadModal.js
www/assets/js/components/ImageLightbox.js
www/assets/js/components/InfiniteScroll.js
www/assets/js/components/LinkPreview.js
www/assets/js/components/LinkText.js
www/assets/js/components/MobileNav.js
www/assets/js/components/RightSidebar.js
www/assets/js/components/SearchBox.js
www/assets/js/components/SideBar.js
www/assets/js/components/ThreadCard.js
www/assets/js/components/ToastStack.js
www/assets/js/components/TopBar.js
www/assets/js/components/UiIcon.js
www/assets/js/core/fx.js
www/assets/js/core/http.js
www/assets/js/core/linkify.js
www/assets/js/core/markdown.js
www/assets/js/core/mention.js
www/assets/js/core/ripple.js
www/assets/js/core/router.js
www/assets/js/core/storage.js
www/assets/js/core/store.js
www/assets/js/core/theme.js
www/assets/js/core/ui.js
www/assets/js/core/utils.js
www/assets/js/core/ws.js
www/assets/js/main.js
www/assets/js/pages/AuthPage.js
www/assets/js/pages/ForumDetail.js
www/assets/js/pages/ForumHome.js
www/assets/js/pages/MessagesPage.js
www/assets/js/pages/MyActivity.js
www/assets/js/pages/NotFound.js
www/assets/js/pages/NotificationsPage.js
www/assets/js/pages/SearchPage.js
www/assets/js/pages/ThreadCreate.js
www/assets/js/pages/ThreadDetail.js
www/assets/js/pages/UserProfile.js
www/assets/js/services/attachments.js
www/assets/js/services/auth.js
www/assets/js/services/forums.js
www/assets/js/services/messages.js
www/assets/js/services/preview.js
www/assets/js/services/threads.js
www/assets/js/services/user.js
www/favicon.ico
www/index.html
www/vendor/vue.esm-browser.prod.js
```

> 清单由 `git ls-files` + 未跟踪的非忽略新文件生成；每个路径均对应上文 12.1–12.13 的实现说明或对应章节。
