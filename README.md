# CampusWall · 南浔高级中学校园墙

一个面向校园的轻量社区：可以浏览帖子、逛版块、发帖、评论、点赞、收藏，也可以查看同学主页和修改自己的账号资料。

- **后端**：C++20 + Drogon + SQLite3 + cpp-jwt + OpenSSL
- **前端**：原生 JavaScript + Vue 3（ESM 浏览器版本，免打包）+ Hash 路由
- **部署形态**：单个 Drogon 进程同时提供 `/api/*` JSON 接口和 `www/` 静态前端

---

## 目录

1. [项目架构](#1-项目架构)
2. [目录结构](#2-目录结构)
3. [快速开始](#3-快速开始)
4. [配置说明](#4-配置说明)
5. [数据库与迁移](#5-数据库与迁移)
6. [认证、角色与权限规则](#6-认证角色与权限规则)
7. [接口通用约定](#7-接口通用约定)
8. [接口总览](#8-接口总览)
9. [接口详细说明](#9-接口详细说明)
10. [前端页面与路由](#10-前端页面与路由)
11. [开发与扩展提示](#11-开发与扩展提示)

---

## 1. 项目架构

### 1.1 总览

```text
┌─────────────────────────────────────────────────────────────┐
│  Browser（www/）                                             │
│  Vue 3 ESM SPA                                               │
│  core/router · core/http · core/storage · core/store        │
│  pages/*   components/*   services/*   assets/css/*         │
└──────────────────────────┬──────────────────────────────────┘
                           │ fetch / JSON / Bearer Token
                           ▼
┌─────────────────────────────────────────────────────────────┐
│  Drogon HTTP Server（C++20）                                  │
│                                                             │
│  AuthFilter（全局）                                           │
│    ├─ 公开路由直接放行，并尝试解析可选 Token                    │
│    └─ 私有路由校验时要求 Authorization: Bearer <accessToken>    │
│                                                             │
│  Controllers                                                  │
│    AuthController · UserController                             │
│    ForumController · ThreadController                          │
│                                                             │
│  Services                                                     │
│    AuthService · UserService                                   │
│    ForumService · ThreadService                               │
│                                                             │
│  IDatabase / Repositories                                     │
│    users · forums · threads · replies · attachments           │
│    likes · favorites · refresh_tokens                        │
└──────────────────────────┬──────────────────────────────────┘
                           ▼
                  SQLite（默认 campus.db）
                  sql/sqlite/00x_*.sql 自动迁移
```

一次请求一般经过：

1. `AuthFilter` 判断路由是否公开，并校验/解析 `accessToken`，把 `userId`、`role` 写入请求属性；
2. Controller 解析 JSON、query、path 参数，做参数格式校验；
3. Service 执行业务规则（权限、长度、匿名、分页、事务等）；
4. Repository 通过 SQLite 执行 SQL，返回模型/DTO；
5. Controller 将 DTO 组装为 JSON，由 Drogon 返回。

### 1.2 后端分层

| 层 | 位置 | 职责 |
|---|---|---|
| 启动与路由注册 | `src/main.cpp` | 加载 Drogon 配置，初始化 JWT，迁移数据库，注册 Filter 和 Controller |
| 控制器 | `src/controllers/` | 路由声明、请求参数解析、响应组装、错误状态码映射 |
| 服务层 | `src/service/` | 权限校验、业务校验、事务、DTO 组装、分页 |
| 仓储接口 | `src/repo/I*.hpp` | 数据访问抽象接口 |
| SQLite 仓储 | `src/repo/sqlite/` | 参数化 SQL、事务内 SQL、软删除等具体实现 |
| 数据库入口 | `src/db/` | `IDatabase` 聚合各 Repository；`DatabaseFactory` 负责迁移与创建 SQLite 实例 |
| 认证 | `src/auth/` | 密码加盐哈希（`PasswordHash`）、JWT 签发与校验（`JwtUtil`） |
| 过滤器 | `src/filters/AuthFilter.*` | 公开/私有路由判定、Bearer Token 校验、注入 `userId`/`role` |
| 公共工具 | `src/common/` | `Config`、`Response`、`Logger`、`Time` |

### 1.3 关键设计

- **仓储接口 + SQLite 实现**：Controller/Service 不直接写 SQL，数据库实现集中在 `Sqlite*Repository`。
- **事务**：关键写操作（发帖并绑定附件/计数、评论并计数、点赞/收藏计数、删除帖子、删除版块、修改密码）使用 `db_.beginTransaction()`，异常时回滚。
- **软删除**：帖子、回复、版块、附件使用 `is_deleted` 标记；列表/详情查询默认过滤已删除记录。删除版块会级联软删除其帖子、回复、附件；删除帖子会软删除回复和附件。
- **令牌机制**：短有效期 access token + 可撤销 refresh token。refresh token 仅以 SHA-256 哈希形式存入 `refresh_tokens` 表。
- **游客能力**：游客可以浏览公开内容和发帖（自动匿名）；点赞、收藏、评论、修改资料、删除帖子等仍需登录。
- **匿名保护**：匿名帖子/评论在列表和详情中隐藏真实 `userId`（返回 `0`）并使用匿名显示名；用户主页的“发布”列表不包含匿名帖子；匿名内容不显示作者主页链接和管理员角标。
- **前端免构建**：`www/vendor/vue.esm-browser.prod.js` 直接通过 import map 加载；后端将 `www/` 作为静态目录提供。

### 1.4 已实现的前端能力

- 首页信息流、版块列表、版块详情、帖子详情、搜索
- 发帖（登录用户可匿名；游客也可发帖并自动匿名）
- 评论、楼中楼回复的展示/发布、点赞、收藏
- 管理员创建/删除版块
- 作者或管理员删除帖子
- 管理员作者金色“管理员”角标（匿名管理员帖子不显示）
- 用户主页：查看他人的发布（不含匿名帖）、点赞、收藏
- 账号设置：修改用户名、个人简介、密码（暂未提供头像修改）
- 响应式布局、登录/注册、验证码、无限滚动等

---

## 2. 目录结构

```text
CampusWall/
├── CMakeLists.txt
├── README.md
├── config/
│   └── config.json                 # Drogon、JWT、SQLite、MinIO 配置
├── sql/sqlite/
│   ├── 001_init.sql                # 基础表结构
│   ├── 002_index.sql               # 索引
│   ├── 003_seed_forums.sql         # 预置版块
│   ├── 004_seed_guest_user.sql     # 系统游客账号（id=0）
│   └── 005_add_user_bio.sql        # users.bio 迁移
├── src/
│   ├── main.cpp
│   ├── auth/                       # JwtUtil、PasswordHash
│   ├── common/                     # Config、Response、Logger、Time
│   ├── controllers/
│   │   ├── AuthController.*
│   │   ├── ForumController.*
│   │   ├── ThreadController.*
│   │   └── UserController.*
│   ├── db/
│   │   ├── IDatabase.hpp
│   │   ├── DatabaseFactory.*
│   │   ├── ITransaction.hpp
│   │   └── sqlite/                 # SqliteDatabase、SqliteStmt、SqliteMigrator、SqliteTransaction
│   ├── filters/AuthFilter.*
│   ├── models/                     # User、Forum、Thread、Reply、Attachment、Like、Favorite、RefreshToken、Cursor …
│   ├── repo/
│   │   ├── I*.hpp                  # 仓储接口
│   │   └── sqlite/                 # 各 SQLite 仓储实现
│   └── service/
│       ├── AuthService.*
│       ├── ForumService.*
│       ├── ThreadService.*
│       └── UserService.*
├── www/
│   ├── index.html
│   ├── favicon.ico
│   ├── vendor/                     # Vue ESM 与本地依赖
│   └── assets/
│       ├── css/                    # base / layout / components / pages / auth / polish / effects / settings / profile / responsive
│       ├── images/                 # 校徽、favicon 等
│       └── js/
│           ├── main.js
│           ├── app.js
│           ├── core/               # router、http、storage、store、utils
│           ├── services/           # auth、forums、threads、user
│           ├── pages/              # ForumHome、ForumDetail、ThreadDetail、ThreadCreate、SearchPage、MyActivity、UserProfile、AuthPage、NotFound
│           └── components/         # TopBar、SideBar、RightSidebar、ThreadCard、InfiniteScroll、弹窗、账号设置等
├── build/                          # CMake 构建目录（生成物）
└── uploads/                        # 附件静态目录（预留）
```

---

## 3. 快速开始

### 3.1 环境依赖

- Linux / WSL / Ubuntu（已在此环境验证）
- 支持 C++20 的 g++ 或 clang++、CMake ≥ 3.16、Ninja 或 Make
- [Drogon](https://github.com/drogonframework/drogon) C++ Web 框架
- JsonCpp、SQLite3、OpenSSL
- `cpp-jwt`（CMake 包名 `cpp-jwt`，目标 `cpp-jwt::cpp-jwt`）
- 浏览器访问前端即可；前端**不需要** Node 构建。Node.js 仅用于可选的 `node --check` 语法检查

### 3.2 构建与运行

```bash
cd ~/projects/CampusWall

# 首次配置（如果 build/ 已存在可跳过）
cmake -S . -B build

# 编译并同步 sql/、config/、www/ 到 build/
cmake --build build -j 4

cd build
./campuswall
```

启动后：

- 站点首页：<http://127.0.0.1:8080/>
- API 基地址：`http://127.0.0.1:8080/api`
- 默认监听地址和端口来自 `config/config.json` 的 `listeners`

> **注意**：程序按当前工作目录读取 `config/config.json`、执行 `sql/sqlite/*.sql`、提供 `www/` 静态文件。`CMakeLists.txt` 中的 `copy_sql_assets`、`copy_config_assets`、`copy_www_assets` 会在每次构建时把源目录复制到 `build/`。因此推荐从 `build/` 目录运行；如果直接修改了 `config/config.json` 或前端文件，重新执行 `cmake --build build` 后再重启，或直接在项目根目录用对应目录结构启动。

### 3.3 首次体验建议

1. 打开页面，点击登录/注册，注册一个普通用户（角色默认 0）；
2. 需要体验管理员功能时，可以直接在数据库里调整角色：

```sql
UPDATE users SET role = 2 WHERE username = '你的用户名';
```

3. 重新登录使新角色生效；
4. 默认版块已由迁移预置：`校园动态`、`浔高瓦友墙`、`浔高GO友墙`、`公告区`（其中公告区仅管理员可发帖）。

---

## 4. 配置说明

配置文件：`config/config.json`。主要结构如下（示例中敏感值请替换为自己的值）：

```json
{
  "listeners": [
    { "address": "0.0.0.0", "port": 8080, "https": false }
  ],
  "app": {
    "number_of_threads": 4,
    "client_max_body_size": "20M",
    "document_root": "./www",
    "home_page": "index.html"
  },
  "custom_config": {
    "db": {
      "sqlite_path": "campus.db"
    },
    "jwt": {
      "secret": "请替换为足够长的随机密钥",
      "issuer": "campus-wall"
    },
    "minio": {
      "endpoint": "127.0.0.1:9000",
      "access_key": "...",
      "secret_key": "...",
      "bucket": "campus-wall",
      "use_https": false,
      "base_url": "http://127.0.0.1/files/"
    }
  }
}
```

| 配置项 | 说明 |
|---|---|
| `listeners` | Drogon 监听配置；默认 `0.0.0.0:8080` |
| `app.document_root` | 静态站点目录，默认 `./www` |
| `app.home_page` | 默认首页文件 `index.html` |
| `app.number_of_threads` | Drogon 工作线程数 |
| `app.client_max_body_size` | 请求体大小上限 |
| `custom_config.db.sqlite_path` | SQLite 数据库文件路径，相对当前工作目录，默认 `campus.db` |
| `custom_config.db.backend` | 可选，默认/当前仅支持 `sqlite` |
| `custom_config.jwt.secret` | JWT HS256 签名密钥；不能为空，也不能保持占位值，否则启动失败 |
| `custom_config.jwt.issuer` | JWT issuer，默认 `campus-wall` |
| `custom_config.minio.*` | 目前只读取并使用 `base_url` 拼接封面 URL；MinIO 上传接口尚未提供 |

> 生产/公网部署请更换 `jwt.secret` 和 MinIO 密钥，不要把真实密钥提交到公开仓库。

---

## 5. 数据库与迁移

### 5.1 自动迁移

`src/db/DatabaseFactory.cpp` 固定按顺序执行：

```text
sql/sqlite/001_init.sql
sql/sqlite/002_index.sql
sql/sqlite/003_seed_forums.sql
sql/sqlite/004_seed_guest_user.sql
sql/sqlite/005_add_user_bio.sql
```

已执行的文件记录在 `schema_migrations(version, applied_at)` 中，不会重复执行。服务启动时会自动对旧数据库补齐 005，为 `users` 添加 `bio` 列。

> 新增结构变更时请新建 `006_*.sql` 并追加到 `kMigrationFiles`，不要修改已经执行过的迁移内容。

### 5.2 表结构概览

| 表 | 说明 | 关键字段 |
|---|---|---|
| `users` | 用户 | `id` PK；`username` 唯一；`password_hash`、`salt`；`bio`；`email` 唯一；`avatar_key`；`role`；`status`；`created_at`、`updated_at` |
| `forums` | 版块 | `name` 唯一；`description`；`sort_order`；`post_role_min`（发帖最低角色）；`thread_count`、`post_count`；`is_deleted` |
| `threads` | 帖子 | `forum_id`；`user_id`；`title`；`content`；`is_anonymous`；`is_official`；`is_pinned`；`reply_count`；`like_count`；`favorite_count`；`is_deleted`；`created_at` |
| `replies` | 评论/楼中楼 | `thread_id`；`user_id`；`parent_reply_id`；`content`；`is_anonymous`；`is_deleted`；`created_at` |
| `likes` | 点赞（多态目标） | `user_id`；`target_type`（1=帖子，2=评论）；`target_id`；唯一约束 `(user_id, target_type, target_id)` |
| `favorites` | 收藏（仅帖子） | `user_id`；`thread_id`；唯一约束 `(user_id, thread_id)` |
| `attachments` | 附件元数据（文件本体在对象存储） | `user_id`；`thread_id`/`reply_id`；`storage_key`；`mime_type`；`file_size`；`status`；`is_deleted` |
| `refresh_tokens` | 刷新令牌（SHA-256 哈希） | `user_id`（唯一，单用户单条活动记录）；`token_hash` 唯一；`expires_at`；`revoked` |
| `reports` | 举报（预留） | `reporter_id`；`target_type`；`target_id`；`reason`；`status`；`handled_by` |

- 时间字段均为 Unix 秒级时间戳（整数），接口原样返回。
- 角色：`0` 普通用户、`1` 版主、`2` 管理员。
- 系统保留游客账号：`id = 0`、`username = '__guest__'`，用于满足游客帖子的外键，不能登录。
- 预置版块：`校园动态`（sort 10）、`浔高瓦友墙`（20）、`浔高GO友墙`（30）、`公告区`（sort 0，`post_role_min = 2`，仅管理员可发帖）。
- `reports` 表、`attachments` 上传以及回复删除目前**没有对外接口**；帖子详情会返回已存在附件的元数据。

---

## 6. 认证、角色与权限规则

### 6.1 角色

| role | 含义 | 发帖权限 |
|---|---|---|
| `0` | 普通用户 | 可发到 `postRoleMin <= 0` 的版块 |
| `1` | 版主 | 可发到 `postRoleMin <= 1` 的版块 |
| `2` | 管理员 | 可发到所有版块（包括公告区 `postRoleMin = 2`） |

- **创建/删除版块**：仅管理员（role ≥ 2）；
- **删除帖子**：作者本人，或管理员（role ≥ 2）；版主（role 1）只能删除自己的帖子；
- **管理员作者角标**：非匿名管理员作者发布的帖子，`isAdminAuthor = true`；管理员匿名发帖时为 `false`；
- 管理角色写在 JWT 的 `role` claim 中。调整数据库中的 `role` 后，请重新登录或刷新令牌，让新 token 携带新角色（部分发帖、版块权限会直接查询数据库中的角色）。

### 6.2 令牌

| 令牌 | 有效期 | 说明 |
|---|---|---|
| `accessToken` | 2 小时 | JWT（HS256）；claims：`userId`、`role`、`type:"access"`、`iss`、`iat`、`exp` |
| `refreshToken` | 7 天 | JWT（HS256）；claims：`userId`、`type:"refresh"`、`iss`、`iat`、`exp`；数据库只存 SHA-256 哈希 |

- 受保护请求统一携带：`Authorization: Bearer <accessToken>`
- 每个用户只保留一条有效的 refresh token 记录；**每次登录/刷新都会替换之前的值**（旧 refreshToken 随即失效）；
- `POST /api/auth/refresh` 会验证 refresh token、撤销旧值并返回新的 `accessToken` + `refreshToken`；
- 如果查到的 refreshToken 记录已被标记为 `revoked = 1`（例如退出登录、改密后再次使用），服务端会撤销该用户所有 refresh token 并返回“安全异常: 请重新登录”；被新令牌替换掉的旧 refreshToken 则返回“Refresh Token 已被撤销或不存在”；
- 登出时撤销请求体里的 refreshToken；
- **修改密码成功后会撤销该用户的全部 refresh token**，需要重新登录。access token 为无状态 JWT，不会被服务端即时拉黑，因此离开设备时请同时清理本地令牌；
- 前端在 `sessionStorage` 保存 `cw.accessToken`；勾选“保持登录”时 refreshToken 与用户信息存于 `localStorage`，否则存于 `sessionStorage`。

### 6.3 游客与匿名

| 行为 | 游客（无 Authorization） | 登录用户 |
|---|---|---|
| 浏览板块/帖子/详情/评论/公开用户主页 | ✅ | ✅ |
| 发帖 `POST /api/threads` | ✅ 自动匿名、`authorId` 对外为 0 | ✅ 可选 `isAnonymous` |
| 发帖携带附件 | ❌ “游客无法上传图片/附件” | ✅（需已有归属的附件 ID） |
| 点赞 / 收藏 / 评论 | ❌ 401 | ✅ |
| 删除帖子 | ❌ 401 | 作者或管理员 |
| 修改用户名/简介/密码 | ❌ 401 | ✅ |
| 查看 `/api/threads/me*` | ❌ 401 | ✅ |

- 公开 GET 路由可以携带可选的 `Authorization: Bearer ...`：若有效，接口会返回该访问者对应的 `isLiked`、`isFavorited`、`canDelete` 等字段；无效 token 在普通公开 GET 上会被当作游客处理。
- 例外：`POST /api/threads` 如果带了 `Authorization` 头但 token 无效/过期，会直接返回 401，而不会静默降级成游客发帖。
- 匿名帖子：列表/详情中 `authorId = 0`、`authorName` 为 `匿名同学`（本人查看时显示 `我（匿名）` 或 `我（匿名发布）`），`isAdminAuthor = false`；`GET /api/users/{id}/threads` 不会返回该用户的匿名帖。
- 匿名评论：`userId = 0`，`authorName` 为 `匿名同学`（本人查看时为 `我（匿名）`）。

### 6.4 公开路由（由 `AuthFilter` 放行）

- `POST /api/auth/register`、`/api/auth/login`、`/api/auth/refresh`、`/api/auth/logout`
- `POST /api/threads`（游客可发帖；带无效 Bearer 头除外）
- `GET /api/threads` 及所有以 `/api/threads/` 开头的 GET 路由（其中 `/api/threads/me*` 仍由控制器要求登录）
- `GET /api/forums`
- `GET /api/users/{id}` 及 `/api/users/{id}/threads|likes|favorites`

其余路由默认需要有效 Bearer Token。

---

## 7. 接口通用约定

### 7.1 请求与响应

- 基地址：`http://127.0.0.1:8080`
- 请求体与响应体均为 UTF-8 JSON；带 JSON 请求体的请求请设置 `Content-Type: application/json`
- 受保护接口需要 `Authorization: Bearer <accessToken>`
- 成功响应直接返回业务字段（不一定有统一的 `code` 字段）；错误响应统一为：

```json
{
  "code": 400,
  "message": "错误说明"
}
```

| HTTP 状态 | 含义 |
|---|---|
| `200` | 查询/更新/切换/删除成功 |
| `201` | 注册、登录、发帖、评论成功 |
| `400` | JSON 或参数格式错误、业务校验失败、权限不足（部分业务错误沿用 400） |
| `401` | 未携带 Token、Token 无效/过期，或未登录访问需要登录的接口 |
| `404` | 资源不存在（帖子详情/回复列表/公开用户主页等） |
| `500` | 服务器内部错误 |

> 部分接口会把“没有权限”“帖子不存在”等业务错误返回为 `400`，请以具体接口的错误说明为准。

### 7.2 常用请求变量

```bash
BASE="http://127.0.0.1:8080"
ACCESS="<登录后获得的 accessToken>"
REFRESH="<登录后获得的 refreshToken>"
ADMIN_ACCESS="<管理员账号的 accessToken>"
```

### 7.3 分页与游标

帖子列表类接口（返回 `{"threads":[...]}`）支持：

| 查询参数 | 说明 |
|---|---|
| `limit` | 每页条数；默认/上限按接口而定（一般默认 20，最大 50；评论默认 50，最大 100） |
| `cursorTime` | 上一页最后一条记录的时间戳（秒） |
| `cursorId` | 上一页最后一条记录的 ID |

- 首页/版块/搜索/我的/用户主页列表：取上一页最后一条帖子（列表项）的 `createdAt` 和 `id` 作为下一页游标；
- 评论列表：按时间正序返回，取上一页最后一条回复的 `createdAt` 和 `id` 继续向后加载；
- 响应不包含 `total` 或 `nextCursor`，前端通过 `items.length === limit` 判断可能还有下一页；
- 游标分页依赖 `(createdAt, id)` 组合，请同时提供 `cursorTime` 与 `cursorId`。

常见排序：

- 首页/版块信息流：置顶帖优先（`is_pinned DESC`），然后按 `created_at DESC, id DESC`；
- 搜索/用户发布/我的发布：`created_at DESC, id DESC`；
- 我的点赞/我的收藏/公开用户点赞/公开用户收藏：按**帖子发布时间** `thread.created_at DESC, thread.id DESC`；
- 评论：`created_at ASC, id ASC`。

### 7.4 通用对象

#### ThreadListItem（帖子列表项）

```json
{
  "id": 12,
  "forumId": 1,
  "authorId": 1,
  "authorName": "alice",
  "title": "校园秋季运动会志愿者招募",
  "contentPreview": "本周五下午的校园秋季运动会需要 12 名志愿者……",
  "isAnonymous": false,
  "isAdminAuthor": false,
  "replyCount": 2,
  "likeCount": 1,
  "isLiked": false,
  "isFavorited": false,
  "coverUrl": "",
  "createdAt": 1766154000
}
```

- `contentPreview` 最多约 240 字节，超长时以 `…` 结尾；
- `coverUrl` 来自首个可用图片附件的 storage key 与 `minio.base_url`；`isAdminAuthor` 表示非匿名管理员作者；
- 匿名帖子：`authorId = 0`、`isAnonymous = true`、`authorName = "匿名同学"`（本人查看列表时为 `"我（匿名）"`）；
- `isLiked`、`isFavorited` 反映**当前访问者**的状态；游客恒为 `false`。

#### ReplyItem（评论项）

```json
{
  "id": 3,
  "userId": 2,
  "authorName": "bob",
  "isAnonymous": false,
  "parentReplyId": null,
  "content": "感谢分享，拍得真好！",
  "createdAt": 1766154100
}
```

匿名评论时 `userId = 0`；`parentReplyId` 为所属父评论 ID 或 `null`。

#### UserProfile（用户资料）

```json
{
  "avatarUrl": "",
  "bio": "喜欢摄影和记录校园的日常。",
  "id": 1,
  "createdAt": 1766154000,
  "username": "alice",
  "role": 0
}
```

邮箱不会通过公开用户资料返回；`avatarUrl` 目前通常为空字符串（暂未提供头像修改接口）。

---

## 8. 接口总览

共 **27** 个已注册接口：

| # | 方法 | 路径 | 权限 | 说明 |
|---|---|---|---|---|
| 1 | POST | `/api/auth/register` | 公开 | 注册并返回令牌 |
| 2 | POST | `/api/auth/login` | 公开 | 登录并返回令牌 |
| 3 | POST | `/api/auth/refresh` | 公开（body 中 refreshToken） | 刷新令牌 |
| 4 | POST | `/api/auth/logout` | 公开（body 中 refreshToken） | 撤销 refreshToken |
| 5 | GET | `/api/user/{id}` | 登录 | 获取用户详情（账号设置使用） |
| 6 | GET | `/api/users/{id}` | 公开 | 获取公开用户主页资料 |
| 7 | POST | `/api/user/modify/username` | 登录 | 修改用户名 |
| 8 | POST | `/api/user/modify/bio` | 登录 | 修改个人简介 |
| 9 | POST | `/api/user/modify/password` | 登录 | 修改密码 |
| 10 | GET | `/api/forums` | 公开 | 获取版块列表 |
| 11 | POST | `/api/forums` | 管理员 | 创建版块 |
| 12 | DELETE | `/api/forums/{id}` | 管理员 | 删除版块 |
| 13 | GET | `/api/threads` | 公开 | 信息流/版块帖子列表 |
| 14 | GET | `/api/threads/search` | 公开 | 搜索帖子 |
| 15 | GET | `/api/threads/{id}` | 公开 | 帖子详情 |
| 16 | POST | `/api/threads` | 公开（游客自动匿名） | 发布帖子 |
| 17 | POST | `/api/threads/delete/{id}` | 登录（作者或管理员） | 删除帖子 |
| 18 | POST | `/api/threads/{id}/like` | 登录 | 切换点赞 |
| 19 | POST | `/api/threads/{id}/favorite` | 登录 | 切换收藏 |
| 20 | GET | `/api/threads/{id}/replies` | 公开 | 帖子评论列表 |
| 21 | POST | `/api/threads/{id}/replies` | 登录 | 发表评论/回复 |
| 22 | GET | `/api/threads/me` | 登录 | 我发布的帖子（含自己的匿名帖） |
| 23 | GET | `/api/threads/me/likes` | 登录 | 我点赞的帖子 |
| 24 | GET | `/api/threads/me/favorites` | 登录 | 我收藏的帖子 |
| 25 | GET | `/api/users/{id}/threads` | 公开 | 用户公开的发布（不含匿名帖） |
| 26 | GET | `/api/users/{id}/likes` | 公开 | 用户点赞过的帖子 |
| 27 | GET | `/api/users/{id}/favorites` | 公开 | 用户收藏的帖子 |

---

## 9. 接口详细说明

### 9.1 认证 Auth

#### 1. 注册

```http
POST /api/auth/register
Content-Type: application/json
```

请求体：

| 字段 | 类型 | 必填 | 说明 |
|---|---|---|---|
| `username` | string | 是 | 3–20 个字符（按 Unicode 字符计）；唯一 |
| `password` | string | 是 | 至少 6 位 |
| `email` | string | 是 | 非空且未被绑定；同一邮箱只能注册一次 |

```bash
curl -s -X POST "$BASE/api/auth/register" \
  -H 'Content-Type: application/json' \
  -d '{"username":"xiaoming","password":"secret123","email":"xiaoming@example.com"}'
```

成功：`201 Created`

```json
{
  "accessToken": "eyJhbGciOiJIUzI1NiJ9...",
  "refreshToken": "eyJhbGciOiJIUzI1NiJ9..."
}
```

常见错误（400）：`JSON格式错误`、`用户名长度需在 3-20 个字符之间`、`密码长度至少为 6 位`、`邮箱地址不能为空`、`该邮箱已被绑定`、`用户名已被注册`。

---

#### 2. 登录

```http
POST /api/auth/login
Content-Type: application/json
```

请求体：`{ "username": "xiaoming", "password": "secret123" }`

```bash
curl -s -X POST "$BASE/api/auth/login" \
  -H 'Content-Type: application/json' \
  -d '{"username":"xiaoming","password":"secret123"}'
```

成功：`201 Created`，响应字段同样是 `accessToken` 与 `refreshToken`。

常见错误（400）：`用户名或密码错误`、`账号已被封禁`。

---

#### 3. 刷新令牌

```http
POST /api/auth/refresh
Content-Type: application/json
```

请求体：`{ "refreshToken": "<refreshToken>" }`；无需 `Authorization`。

```bash
curl -s -X POST "$BASE/api/auth/refresh" \
  -H 'Content-Type: application/json' \
  -d "{\"refreshToken\":\"$REFRESH\"}"
```

成功：`200 OK`

```json
{
  "accessToken": "新的 accessToken",
  "refreshToken": "新的 refreshToken"
}
```

- 旧的 refreshToken 会立即失效，客户端必须保存新返回的两个令牌；
- 失败返回 400，消息如 `Refresh Token 无效或已过期`、`Refresh Token 已被撤销或不存在`、`安全异常: 请重新登录`。

---

#### 4. 退出登录

```http
POST /api/auth/logout
Content-Type: application/json
```

请求体：`{ "refreshToken": "<refreshToken>" }`；按当前路由设计不需要 `Authorization`。

```bash
curl -s -X POST "$BASE/api/auth/logout" \
  -H 'Content-Type: application/json' \
  -d "{\"refreshToken\":\"$REFRESH\"}"
```

成功：`200 OK`，空 JSON（`null`）。前端同时清除本地登录态。

---

### 9.2 用户与账号设置

#### 5. 获取用户详情（需登录）

```http
GET /api/user/{id}
Authorization: Bearer <accessToken>
```

```bash
curl -s "$BASE/api/user/1" -H "Authorization: Bearer $ACCESS"
```

成功：`200 OK`

```json
{
  "avatarUrl": "",
  "bio": "喜欢摄影和记录校园的日常。",
  "id": 1,
  "createdAt": 1766154000,
  "username": "alice",
  "role": 0
}
```

- 前端“账号设置”页面使用该接口加载自己的资料；
- 未登录返回 401；公开主页请改用 `/api/users/{id}`。

---

#### 6. 获取公开用户主页资料

```http
GET /api/users/{id}
```

```bash
curl -s "$BASE/api/users/1"
```

成功：`200 OK`，返回 `id`、`username`、`bio`、`role`、`createdAt`、`avatarUrl`（不返回邮箱）。

- 无需登录；
- `id` 不存在、为 `0`（游客系统账号）或被封禁/不可见时返回 `404`：`{"code":404,"message":"用户不存在"}`。

---

#### 7. 修改用户名

```http
POST /api/user/modify/username
Authorization: Bearer <accessToken>
Content-Type: application/json
```

请求体：`{ "username": "newname" }`

```bash
curl -s -X POST "$BASE/api/user/modify/username" \
  -H "Authorization: Bearer $ACCESS" -H 'Content-Type: application/json' \
  -d '{"username":"newname"}'
```

成功：`200 OK`

```json
{
  "message": "用户名修改成功",
  "username": "newname"
}
```

规则与错误：

- 新用户名 3–20 个字符（按 Unicode 字符计）；
- 不能与当前用户名相同：`新用户名不能与原用户名相同`；
- 已被占用：`用户名已被占用`；
- 用户名更新后，旧帖子显示的 `authorName` 随用户表实时变化；`accessToken` 不包含用户名，无需因改名重新登录（前端需同步本地 `cw.user.username`）。

---

#### 8. 修改个人简介

```http
POST /api/user/modify/bio
Authorization: Bearer <accessToken>
Content-Type: application/json
```

请求体：`{ "bio": "新的个人简介" }`

```bash
curl -s -X POST "$BASE/api/user/modify/bio" \
  -H "Authorization: Bearer $ACCESS" -H 'Content-Type: application/json' \
  -d '{"bio":"一名热爱校园生活的普通同学。"}'
```

成功：`200 OK`

```json
{
  "message": "个人简介修改成功",
  "bio": "一名热爱校园生活的普通同学。"
}
```

规则与错误：

- 最多 200 个字符（按 Unicode 字符计）：`个人简介不能超过200字`；
- 不能与原简介完全相同：`原简介和新简介不能相同`；
- 可传空字符串来清空简介。

---

#### 9. 修改密码

```http
POST /api/user/modify/password
Authorization: Bearer <accessToken>
Content-Type: application/json
```

请求体：

| 字段 | 类型 | 必填 | 说明 |
|---|---|---|---|
| `oldPassword` | string | 是 | 当前密码 |
| `newPassword` | string | 是 | 新密码，至少 6 位，且不能与当前密码相同 |

```bash
curl -s -X POST "$BASE/api/user/modify/password" \
  -H "Authorization: Bearer $ACCESS" -H 'Content-Type: application/json' \
  -d '{"oldPassword":"secret123","newPassword":"newsecret456"}'
```

成功：`200 OK`

```json
{
  "message": "密码修改成功，请重新登录"
}
```

常见错误（400）：`原密码和新密码不能为空`、`原密码不正确`、`新密码长度至少为 6 位`、`新密码不能与原密码相同`。

成功后该用户的全部 refresh token 会被撤销；请清除本地令牌并使用新密码重新登录。旧的 access token 是无状态 JWT，服务端不会立即拉黑，过期时间为 2 小时。

---

### 9.3 版块 Forum

#### 10. 版块列表

```http
GET /api/forums
```

```bash
curl -s "$BASE/api/forums"
```

成功：`200 OK`

```json
{
  "forums": [
    {
      "id": 1,
      "name": "校园动态",
      "description": "校园新闻、活动通知",
      "postRoleMin": 0,
      "threadCount": 4,
      "postCount": 0,
      "sortOrder": 10
    },
    {
      "id": 4,
      "name": "公告区",
      "description": "官方公告，仅管理员可发帖",
      "postRoleMin": 2,
      "threadCount": 0,
      "postCount": 0,
      "sortOrder": 0
    }
  ]
}
```

- 按 `sortOrder ASC, id ASC` 排序，不返回已删除版块；
- `postRoleMin`：`0` 所有用户（含游客）、`1` 版主及以上、`2` 仅管理员；
- `postCount` 与 `threadCount` 在发帖/删帖时同步增减，当前均表示该版块的帖子数，并未单独统计评论数。

---

#### 11. 创建版块（管理员）

```http
POST /api/forums
Authorization: Bearer <管理员 accessToken>
Content-Type: application/json
```

请求体：

| 字段 | 类型 | 必填 | 说明 |
|---|---|---|---|
| `name` | string | 是 | 1–50 个字符；唯一 |
| `description` | string | 否 | 最多 200 个字符 |
| `postRoleMin` | number | 否 | 默认 `0`；合法值 `0`/`1`/`2` |

```bash
curl -s -X POST "$BASE/api/forums" \
  -H "Authorization: Bearer $ADMIN_ACCESS" \
  -H 'Content-Type: application/json' \
  -d '{"name":"摄影交流","description":"用镜头记录校园","postRoleMin":0}'
```

成功：`201 Created`

```json
{
  "forumId": 5
}
```

常见错误（400）：`没有权限创建板块`、`板块名称不能为空且不能超过50字`、`板块描述不能超过200字`、`发帖最低角色参数不合法`、`该板块名称已存在`。

- 仅管理员（`role >= 2`）可调用；
- 新创建的版块 `sortOrder` 默认为 0，会排在默认顺序较前的位置。

---

#### 12. 删除版块（管理员）

```http
DELETE /api/forums/{id}
Authorization: Bearer <管理员 accessToken>
```

无需请求体。

```bash
curl -s -X DELETE "$BASE/api/forums/5" \
  -H "Authorization: Bearer $ADMIN_ACCESS"
```

成功：`200 OK`，空 JSON（`null`）。

- 仅管理员可调用；普通用户返回 400 `没有权限删除板块`；未登录返回 401；
- 版块不存在或已删除：`404`，`{"code":404,"message":"板块未找到"}`；
- 删除在一个事务内软删除版块下所有帖子、回复、附件及版块本身，并从版块列表和广场中隐藏。

---

### 9.4 帖子 Thread

#### 13. 帖子列表 / 信息流

```http
GET /api/threads
```

查询参数：

| 参数 | 说明 |
|---|---|
| `forumId` | 可选；大于 0 时只返回该版块帖子；非数字返回 400 `forumId 参数格式错误` |
| `limit` | 默认 20，最大 50 |
| `cursorTime`、`cursorId` | 可选游标 |

```bash
# 最新信息流
curl -s "$BASE/api/threads?limit=20"

# 只看版块 1，并带访问者 Token 以获取 isLiked/isFavorited
curl -s "$BASE/api/threads?forumId=1&limit=20" -H "Authorization: Bearer $ACCESS"

# 下一页
curl -s "$BASE/api/threads?limit=20&cursorTime=1766154000&cursorId=12"
```

成功：`200 OK`，`{"threads":[ThreadListItem, ...]}`。

- 公开接口；`isLiked`、`isFavorited` 反映当前 Token（或游客）的状态；
- 置顶帖优先，再按发布时间倒序。

---

#### 14. 搜索帖子

```http
GET /api/threads/search?keyword=运动会&limit=20
```

查询参数：

| 参数 | 说明 |
|---|---|
| `keyword` | 必填；按标题或正文 `LIKE %keyword%` 匹配 |
| `limit` | 默认 20，最大 50 |
| `cursorTime`、`cursorId` | 可选游标 |

```bash
curl -s --get "$BASE/api/threads/search" \
  --data-urlencode 'keyword=运动会' \
  --data-urlencode 'limit=10'
```

成功：`200 OK`，`{"threads":[ThreadListItem, ...]}`，按发布时间倒序。

错误：空关键词返回 400 `搜索关键词不能为空`；其他异常返回 400。

---

#### 15. 帖子详情

```http
GET /api/threads/{id}
```

```bash
curl -s "$BASE/api/threads/12"
curl -s "$BASE/api/threads/12" -H "Authorization: Bearer $ACCESS"
```

成功：`200 OK`

```json
{
  "id": 12,
  "forumId": 1,
  "title": "校园秋季运动会志愿者招募",
  "content": "本周五下午的校园秋季运动会需要 12 名志愿者……",
  "authorId": 1,
  "authorName": "alice",
  "isAnonymous": false,
  "isAdminAuthor": false,
  "likeCount": 1,
  "replyCount": 2,
  "favoriteCount": 1,
  "isLiked": false,
  "isFavorited": false,
  "createdAt": 1766154000,
  "canDelete": false,
  "attachments": [
    { "id": 3, "url": "/files/2026/12/demo.jpg", "mime": "image/jpeg" }
  ]
}
```

字段补充：

- `canDelete`：当前访问者若为作者本人或管理员（role ≥ 2）则为 `true`，否则 `false`；游客查看恒为 `false`；
- `attachments`：已绑定的附件元数据（没有则为空数组）；URL 为接口拼好的地址，文件本体目前没有上传接口；
- 匿名帖：`authorId = 0`、`authorName = "匿名同学"`（作者本人查看时为 `"我（匿名发布）"`）、`isAnonymous = true`、`isAdminAuthor = false`；
- 帖子不存在、已删除或内容不可用：`404`，`{"code":404,"message":"帖子不存在或已被删除"}`。

---

#### 16. 发布帖子（登录用户 / 游客）

```http
POST /api/threads
Content-Type: application/json
Authorization: Bearer <accessToken>   # 可省略（游客）
```

请求体：

| 字段 | 类型 | 必填 | 说明 |
|---|---|---|---|
| `forumId` | number | 是 | 目标版块 ID；必须存在且未删除 |
| `title` | string | 是 | 非空，不超过 100（实现按字节校验） |
| `content` | string | 是 | 非空，不超过 20000（实现按字节校验） |
| `isAnonymous` | boolean | 否 | 登录用户是否匿名；默认 `false`；游客会被强制匿名 |
| `attachmentIds` | number[] | 否 | 要绑定的附件 ID 数组；最多 9 个；游客不可用 |

```bash
# 登录用户发帖
curl -s -X POST "$BASE/api/threads" \
  -H "Authorization: Bearer $ACCESS" -H 'Content-Type: application/json' \
  -d '{"forumId":1,"title":"校园秋季运动会志愿者招募","content":"本周五下午需要 12 名志愿者……","isAnonymous":false}'

# 游客发帖（自动匿名）
curl -s -X POST "$BASE/api/threads" \
  -H 'Content-Type: application/json' \
  -d '{"forumId":1,"title":"匿名树洞","content":"今天食堂的红烧肉真不错。"}'
```

成功：`201 Created`

```json
{
  "threadId": 13,
  "message": "发帖成功"
}
```

业务规则与常见错误（400）：

- `请选择要发布的版块`、`版块不存在或已被删除`；
- `标题不能为空且不能超过100字`、`正文不能为空且不能超过2万字`；
- `该版块仅管理员可发帖`（`postRoleMin = 2` 且当前用户不是管理员）或 `当前账号没有权限在该版块发帖`；
- `游客无法上传图片/附件，请登录后再试`；
- 附件 ID 不属于当前用户/未就绪/数量超过 9 时返回对应错误；
- 游客发帖时 `isAnonymous` 被忽略并强制设为匿名，服务端会使用系统游客账号（id=0）保存，但对外展示为匿名；
- 携带了无效/过期 `Authorization` 头的游客发帖请求返回 `401`，不会降级为匿名发布。

---

#### 17. 删除帖子

```http
POST /api/threads/delete/{threadId}
Authorization: Bearer <accessToken>
```

> 注意：该接口使用 **POST**，路径中带 `/delete/`，不是 `DELETE /api/threads/{id}`。无需请求体。

```bash
curl -s -X POST "$BASE/api/threads/delete/12" \
  -H "Authorization: Bearer $ACCESS"
```

成功：`200 OK`

```json
{
  "message": "删除成功"
}
```

权限与效果：

- 未登录：401（`请先登录后再删除帖子` 或 Filter 的缺少 Token 提示）；
- 作者本人可以删除自己的帖子（包括匿名帖）；管理员可以删除任意帖子；其他用户返回 400 `没有权限删除该帖子`；
- 版主（role 1）只能删除自己的帖子；
- 成功后帖子及评论/附件软删除，对应版块的 `threadCount` 减 1，帖子不再出现在列表/详情/公开主页中；
- 帖子不存在或已删除：400 `帖子不存在或已被删除`。

---

#### 18. 点赞 / 取消点赞（切换）

```http
POST /api/threads/{threadId}/like
Authorization: Bearer <accessToken>
```

无需请求体。

```bash
curl -s -X POST "$BASE/api/threads/12/like" \
  -H "Authorization: Bearer $ACCESS"
```

成功：`200 OK`

```json
{
  "liked": true,
  "likeCount": 2
}
```

- 这是**切换**操作：未点赞则点赞并返回 `liked: true`；已点赞则取消并返回 `liked: false`；重复调用会往返切换；
- 游客/未登录：401 `请先登录后再点赞`；
- 帖子不存在：400 `帖子不存在或已被删除`。

---

#### 19. 收藏 / 取消收藏（切换）

```http
POST /api/threads/{threadId}/favorite
Authorization: Bearer <accessToken>
```

无需请求体。

```bash
curl -s -X POST "$BASE/api/threads/12/favorite" \
  -H "Authorization: Bearer $ACCESS"
```

成功：`200 OK`

```json
{
  "favorited": true,
  "favoriteCount": 3
}
```

- 切换逻辑与点赞相同；
- 游客：401 `请先登录后再收藏`；
- 帖子不存在：400 `帖子不存在或已被删除`。

---

#### 20. 评论列表

```http
GET /api/threads/{threadId}/replies
```

查询参数：

| 参数 | 说明 |
|---|---|
| `limit` | 默认 50，最大 100 |
| `cursorTime`、`cursorId` | 可选；取上一页最后一条回复的 `createdAt`/`id`，返回其后的评论（按时间正序、ID 正序） |

```bash
curl -s "$BASE/api/threads/12/replies?limit=50"
curl -s "$BASE/api/threads/12/replies?limit=50&cursorTime=1766154100&cursorId=3"
```

成功：`200 OK`

```json
{
  "replies": [
    {
      "id": 3,
      "userId": 2,
      "authorName": "bob",
      "isAnonymous": false,
      "parentReplyId": null,
      "content": "感谢分享，拍得真好！",
      "createdAt": 1766154100
    }
  ]
}
```

- 评论按时间正序返回；
- 匿名评论 `userId = 0`、`isAnonymous = true`、`authorName` 为 `匿名同学`（本人查看时为 `我（匿名）`）；匿名评论不暴露真实用户 ID；
- 帖子不存在：404。

---

#### 21. 发表评论 / 回复评论

```http
POST /api/threads/{threadId}/replies
Authorization: Bearer <accessToken>
Content-Type: application/json
```

请求体：

| 字段 | 类型 | 必填 | 说明 |
|---|---|---|---|
| `content` | string | 是 | 评论内容；去除首尾空白后非空，最多 2000（实现按字节校验） |
| `isAnonymous` | boolean | 否 | 是否匿名，默认 `false` |
| `parentReplyId` | number \| null | 否 | 要回复的父评论 ID；必须属于同一帖子 |

```bash
# 普通评论
curl -s -X POST "$BASE/api/threads/12/replies" \
  -H "Authorization: Bearer $ACCESS" -H 'Content-Type: application/json' \
  -d '{"content":"感谢分享，拍得真好！"}'

# 匿名回复某条评论
curl -s -X POST "$BASE/api/threads/12/replies" \
  -H "Authorization: Bearer $ACCESS" -H 'Content-Type: application/json' \
  -d '{"content":"匿名支持一下","isAnonymous":true,"parentReplyId":3}'
```

成功：`201 Created`

```json
{
  "replyId": 4,
  "message": "评论成功"
}
```

常见错误（400）：`评论内容不能为空`、`评论内容不能超过2000字`、`要回复的评论不存在`、`帖子不存在或已被删除`。未登录返回 401 `请先登录后再评论`。

---

#### 22. 我发布的帖子

```http
GET /api/threads/me
Authorization: Bearer <accessToken>
```

查询参数：`limit`（默认 20，最大 50）、`cursorTime`、`cursorId`。

```bash
curl -s "$BASE/api/threads/me?limit=20" -H "Authorization: Bearer $ACCESS"
```

成功：`200 OK`，`{"threads":[ThreadListItem, ...]}`。

- 与公开用户主页不同：这里会包含**自己发布的匿名帖**（作者名显示为 `我（匿名）`，`authorId = 0`）；
- 未登录/无效 token：401 `请先登录`。

---

#### 23. 我点赞的帖子

```http
GET /api/threads/me/likes
Authorization: Bearer <accessToken>
```

查询参数同上。

```bash
curl -s "$BASE/api/threads/me/likes?limit=20" -H "Authorization: Bearer $ACCESS"
```

成功：`200 OK`，`{"threads":[...]}`。返回的列表项 `isLiked` 对该用户为 `true`；排序按帖子发布时间倒序。

---

#### 24. 我收藏的帖子

```http
GET /api/threads/me/favorites
Authorization: Bearer <accessToken>
```

查询参数同上。

```bash
curl -s "$BASE/api/threads/me/favorites?limit=20" -H "Authorization: Bearer $ACCESS"
```

成功：`200 OK`，`{"threads":[...]}`；`isFavorited` 对该用户为 `true`。

---

### 9.5 公开用户主页内容

以下接口无需登录，可携带可选 Token 以得到访问者自己的 `isLiked`/`isFavorited` 状态。

#### 25. 用户公开发布的帖子

```http
GET /api/users/{id}/threads
```

查询参数：`limit`（默认 20，最大 50）、`cursorTime`、`cursorId`（取自上一页最后一条帖子的 `createdAt`/`id`）。

```bash
curl -s "$BASE/api/users/1/threads?limit=20"
```

成功：`200 OK`，`{"threads":[ThreadListItem, ...]}`。

- **只返回非匿名帖子**；匿名帖不会关联到该用户的公开主页；
- 目标用户不存在、为游客账号或被封禁：`404` `{"code":404,"message":"用户不存在"}`。

---

#### 26. 用户点赞过的帖子

```http
GET /api/users/{id}/likes
```

```bash
curl -s "$BASE/api/users/1/likes?limit=20"
```

成功：`200 OK`，`{"threads":[...]}`；按帖子发布时间倒序，包含该用户点赞过且未删除的帖子（含其点赞过的匿名帖子，但作者仍以匿名显示）。

---

#### 27. 用户收藏的帖子

```http
GET /api/users/{id}/favorites
```

```bash
curl -s "$BASE/api/users/1/favorites?limit=20"
```

成功：`200 OK`，`{"threads":[...]}`；按帖子发布时间倒序。

---

---

## 10. 前端页面与路由

前端位于 `www/`，由后端以静态站点方式提供；使用 Hash 路由，不需要服务器 rewrite。

| 地址 | 页面 | 说明 |
|---|---|---|
| `#/` | `ForumHome`（最新） | 广场信息流 + 版块入口 |
| `#/?tab=forums` | `ForumHome`（版块） | 版块卡片列表；管理员可见创建/删除按钮 |
| `#/forum/{id}` | `ForumDetail` | 版块信息与帖子列表 |
| `#/thread/{id}` | `ThreadDetail` | 帖子详情、点赞、收藏、评论、作者/管理员删除 |
| `#/new` | `ThreadCreate` | 发帖（游客可发，自动匿名） |
| `#/search?q=...` | `SearchPage` | 帖子搜索 |
| `#/me?tab=posts` | `MyActivity` | 我的帖子 |
| `#/me?tab=likes` | `MyActivity` | 我的点赞 |
| `#/me?tab=favorites` | `MyActivity` | 我的收藏 |
| `#/me?tab=settings` | `MyActivity` → `AccountSettings` | 账号设置：用户名、简介、密码（无头像修改） |
| `#/user/{id}?tab=posts\|likes\|favorites` | `UserProfile` | 公开用户主页（资料、发布、点赞、收藏） |
| `#/auth` | `AuthPage` | 登录/注册、验证码；`?mode=register` 直接注册；`?redirect=...` 登录后回跳 |
| 其他 | `NotFound` | 404 |

### 10.1 前端分层

- `core/router.js`：解析 `location.hash` 为 `{path, query}`，提供 `navigate` 与 hashchange 监听；
- `core/http.js`：统一 `request()`，自动附加 `Authorization`，access token 临近过期时自动用 refresh token 刷新，401 时尝试刷新并重试；统一抛出 `ApiError(message, status, payload)`；
- `core/storage.js`：管理登录态（`cw.accessToken`、`cw.refreshToken`、`cw.user`），根据“保持登录”决定存储位置，改名后同步 `cw.user.username`；
- `core/store.js`：全局响应式 `appState`（session、toasts、sheetOpen）、Toast 与退出逻辑；
- `core/utils.js`：头像文字/配色、时间格式化、角色名称等通用函数；
- `services/*.js`：按领域封装接口，返回解包后的数据（如 `threads` 数组）；
- `pages/*.js`：路由页面；`components/*.js`：可复用 UI（顶栏、侧栏、帖子卡片、输入组件、弹窗、无限滚动、账号设置面板等）；
- `assets/css/`：按 `base → layout → components → pages → auth → polish → effects → settings → profile → responsive` 分层加载，主题为白底、细线、蓝色主色的 X 风格，并带轻量玻璃质感。

### 10.2 前端鉴权与状态约定

- accessToken 仅保存于 `sessionStorage`；
- 勾选“在此设备保持登录”时 refresh token 与用户信息保存在 `localStorage`，否则保存在 `sessionStorage`；
- 退出登录或修改密码成功后清除本地登录态；修改密码后自动跳转登录页并带上 `redirect=/me?tab=settings`；
- 修改用户名成功后立即同步顶栏、侧栏和本地用户信息的显示名，无需重新登录。

---

## 11. 开发与扩展提示

### 11.1 增加接口的一般步骤

1. 在对应的 `I*Repository` 声明数据访问方法，并在 `Sqlite*Repository` 实现；
2. 在 Service 中编写业务规则（权限、长度、匿名、事务等）；
3. 在 Controller 的 `METHOD_LIST_BEGIN` 注册路由，并实现解析与响应；
4. 如需认证，确保路由绑定 `"AuthFilter"`；如属公开接口，在 `AuthFilter::isPublic` 中明确加入；
5. 新 Controller 需要在 `src/main.cpp` 中 `registerController(...)`；
6. 使用 `cmake --build build` 重新编译（新 `.cpp` 会被 `CMakeLists.txt` 的 `file(GLOB_RECURSE ... CONFIGURE_DEPENDS)` 发现）。

### 11.2 新增数据库迁移

- 在 `sql/sqlite/` 新建按编号递增的 SQL 文件，例如 `006_xxx.sql`；
- 将其路径加入 `src/db/DatabaseFactory.cpp` 的 `kMigrationFiles`；
- 不要修改已执行过的旧迁移；迁移器按文件名记录在 `schema_migrations` 中，同一迁移只会执行一次；
- 迁移中的 `PRAGMA` 会由 `SqliteMigrator` 自动拆分到事务之前执行。

### 11.3 更新前端

- 直接修改 `www/` 下的文件，不需要 npm 构建；
- 在 `build/` 运行时，请重新执行 `cmake --build build` 把 `www/` 同步到 `build/www/`，再刷新页面（必要时强制刷新以绕过浏览器缓存）；
- 可选用 Node.js 检查模块语法：对每个 `www/assets/js/**/*.js` 复制为 `.mjs` 后执行 `node --check`。

### 11.4 当前未提供的接口 / 能力

- 用户头像上传/更换（`users.avatar_key` 字段存在，但暂无修改接口；前端账号设置按要求暂未提供头像修改）；
- 附件上传（`attachments` 表和详情返回已存在附件的元数据/URL，但没有上传路由）；
- 删除/修改评论；
- 举报处理接口（`reports` 仅为表结构预留）；
- 管理员编辑版块其他属性（目前只有创建和删除版块）。

### 11.5 安全与部署提醒

- 部署前务必替换 `config/config.json` 中的 JWT secret 与 MinIO 凭据；
- 生产环境建议在 Drogon 前加 HTTPS 反向代理；
- access token 有效期 2 小时且无状态，登出/改密后旧 access token 在有效期内仍可能被使用；对安全要求更高可自行缩短有效期或引入 token 黑名单/版本号；
- 密码使用随机盐 + SHA-256 存储；如面向公网，建议升级为 bcrypt/Argon2 等慢哈希；
- 数据库文件（如 `campus.db`）、构建目录和临时日志不要提交到公开仓库。

---

## 附：最小调用流程

```bash
BASE="http://127.0.0.1:8080"

# 1. 注册（返回 accessToken / refreshToken）
curl -s -X POST "$BASE/api/auth/register" \
  -H 'Content-Type: application/json' \
  -d '{"username":"alice","password":"secret123","email":"alice@example.com"}'

# 2. 登录（把 <ACCESS> 换成返回的 accessToken）
curl -s -X POST "$BASE/api/auth/login" \
  -H 'Content-Type: application/json' \
  -d '{"username":"alice","password":"secret123"}'

# 3. 逛版块与帖子
curl -s "$BASE/api/forums"
curl -s "$BASE/api/threads?limit=20"

# 4. 发帖
curl -s -X POST "$BASE/api/threads" \
  -H "Authorization: Bearer <ACCESS>" -H 'Content-Type: application/json' \
  -d '{"forumId":1,"title":"你好，校园墙","content":"这是我的第一条帖子。"}'

# 5. 查看帖子、评论、点赞、收藏
curl -s "$BASE/api/threads/1"
curl -s "$BASE/api/threads/1/replies"
curl -s -X POST "$BASE/api/threads/1/like" -H "Authorization: Bearer <ACCESS>"
curl -s -X POST "$BASE/api/threads/1/favorite" -H "Authorization: Bearer <ACCESS>"

# 6. 查看用户主页（无需登录）
curl -s "$BASE/api/users/1"
curl -s "$BASE/api/users/1/threads"
curl -s "$BASE/api/users/1/likes"
curl -s "$BASE/api/users/1/favorites"
```
