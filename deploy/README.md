# CampusWall 本地部署（MinIO + nginx）

> 云服务器（Ubuntu 24.04+ x86_64）一键部署见 [cloud/README.md](cloud/README.md) 与 `cloud/install.sh`；本页是 WSL 本地开发环境的 nginx/MinIO/systemd 配置记录。

本目录给出本项目在 WSL Ubuntu 上使用的对象存储与反向代理配置。当前环境已实际安装并启动：

| 组件 | 路径 / 配置 | 监听 |
|---|---|---|
| MinIO Community（S3 兼容） | `/usr/local/bin/minio`，systemd 服务 `minio-campuswall.service`，数据目录 `/var/lib/minio/campus-wall` | `127.0.0.1:9000`（API）、`127.0.0.1:9001`（Console） |
| nginx 1.28 | 站点配置软链 `/etc/nginx/sites-available/campuswall` → `deploy/nginx/campuswall.conf` | `0.0.0.0:8080`（网站入口） |
| CampusWall 后端 | systemd 服务 `campuswall.service`，工作目录 `/home/chuanyuuu/projects/CampusWall`（使用根目录 `campus.db` / `config` / `www`） | `127.0.0.1:8081`（只由 nginx 反代访问） |

访问入口：**http://localhost:8080**（`:8080` 的 nginx 再反代内部 `:8081`；`/files/` 反代 MinIO 的 `campus-wall` bucket；`/ws` 支持 WebSocket）。

> 之前直接访问 Drogon 的 `:8080` 现在由 nginx 占用，Drogon 已改为仅本机 `127.0.0.1:8081`。如需直接测试后端，可访问 `http://127.0.0.1:8081`（WSL 内部，Drogon 也提供 `/files/...` 的只读 MinIO 转发，附件可显示），正常使用请走 nginx 的 `http://localhost:8080`。

## 一键检查/启动

```bash
# WSL 内
systemctl status minio-campuswall nginx campuswall --no-pager
sudo nginx -t
sudo systemctl start minio-campuswall nginx campuswall
```

后端服务 `campuswall.service` 已启用（异常退出自动重启），模板见 `deploy/systemd/campuswall.service`。查看日志：

```bash
sudo journalctl -u campuswall -n 100 --no-pager
sudo systemctl restart campuswall     # 重新编译后重启
```

## MinIO 安装记录（环境此前未安装）

1. 下载 MinIO 社区版（官方最后一批带二进制的版本）：
   `RELEASE.2025-09-07T16-13-09Z` 的 `minio.linux-amd64`，校验 SHA-256 后安装到 `/usr/local/bin/minio`。
   官方旧下载地址 `dl.min.io/server/...` 已返回 410，当前 `dl.min.io/aistor/...` 二进制是 AIStor 许可版，未授权时所有 S3 操作会被拒绝，因此不能用于本项目。
2. 创建系统用户 `minio-user` 和数据目录 `/var/lib/minio/campus-wall`。
3. 写入 `/etc/default/minio-campuswall`（权限 600，含 `MINIO_ROOT_USER`、`MINIO_ROOT_PASSWORD`、`MINIO_VOLUMES`、`MINIO_OPTS`），凭据与 `config/config.json` 的 `custom_config.minio.access_key/secret_key` 保持一致。
4. 安装并启用 `minio-campuswall.service`（模板见 `deploy/systemd/minio-campuswall.service`）。
5. 后端启动时会通过 `MinioClient` 自动检查/创建 `campus-wall` bucket，并设置只读公开策略（允许通过 nginx 的 `/files/` 读取）。

MinIO 环境变量模板：`deploy/minio/minio.env.example`。**不要把真实密钥提交到仓库**；`config/config.json` 为本地配置。

## nginx 安装记录

```bash
sudo apt-get update
sudo apt-get install -y nginx
sudo ln -sf "$PWD/deploy/nginx/campuswall.conf" /etc/nginx/sites-available/campuswall
sudo ln -sf /etc/nginx/sites-available/campuswall /etc/nginx/sites-enabled/campuswall
sudo rm -f /etc/nginx/sites-enabled/default
sudo nginx -t && sudo systemctl enable --now nginx
```

核心路由：

- `/api/*` → `127.0.0.1:8081` JSON API；
- `/ws` → `127.0.0.1:8081`（WebSocket Upgrade）；
- `/files/<key>` → `http://127.0.0.1:9000/campus-wall/<key>`，仅允许 GET/HEAD，公开只读；上传仍必须走受登录保护的 `POST /api/attachments/upload`；
- `/` → `127.0.0.1:8081`（Drogon 提供的 `www/` 静态前端）。

`client_max_body_size 120m` 与后端配置匹配；发帖图片单张 20MB、视频单个 100MB，头像单张 5MB。

## 启动顺序

1. `minio-campuswall`（9000）
2. `nginx`（8080）
3. `campuswall.service`（Drogon 8081，systemd 自动启动；工作目录为项目根目录）

> 不要同时手动运行 `./build/campuswall`：它也会读取同一份 `config/config.json` 并监听 8081，可能与 systemd 服务冲突。后端统一用 `sudo systemctl restart campuswall` 启停。前端静态文件从项目根目录 `www/` 提供；修改后执行 `cmake --build build` 同步 `build/www/`，当前 systemd 服务无需重启即可读取新的 `www/`。

后端启动时会检查 MinIO bucket；如果 MinIO 未启动，日志提示 `MinIO storage not ready`，站点仍可运行，但上传接口会失败。建议先启动 MinIO 再启动后端。
