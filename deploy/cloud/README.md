# 云服务器部署（Ubuntu 24.04+ / x86_64）

适用于新购的 Ubuntu 24.04 / 26.04 x86_64 云服务器（glibc ≥ 2.38）。脚本会：

1. 安装 nginx、运行时依赖；
2. 安装 MinIO Community（release `RELEASE.2025-09-07T16-13-09Z`，SHA-256 校验）；
3. 下载 GitHub Release 资产 `CampusWall-v1.0.3-amd64.tar.gz` 并校验；
4. 解压到 `/opt/campuswall`（保留已有的 `config/config.json` 与数据库）；
5. 生成随机 JWT secret 与 MinIO root 凭据，写入 `config/config.json` 和 `/etc/default/minio-campuswall`；
6. 写入并启动 `minio-campuswall.service`、`campuswall.service`、`nginx.service`；
7. 默认 nginx 监听 **80**，反代后端 `127.0.0.1:8081`、MinIO `/files/`、WebSocket `/ws`。

## 一键安装

在云服务器上以 root 执行：

```bash
curl -fsSL https://github.com/chuanyuuu/CampusWall/releases/download/v1.0.3/install.sh -o install.sh
sudo bash install.sh
```

默认访问地址：`http://<服务器公网IP>/`。安装脚本结束时也会打印公网访问地址。

> **安全组 / 防火墙**：需要放行 TCP 80（若设置 `PUBLIC_PORT` 则放行该端口）。后端 8081、MinIO 9000/9001 只绑定 `127.0.0.1`，无需也不应该暴露公网。

## 可选参数

```bash
sudo PUBLIC_PORT=80 BACKEND_PORT=8081 MINIO_PORT=9000 MINIO_CONSOLE_PORT=9001 \
     MINIO_BUCKET=campus-wall INSTALL_DIR=/opt/campuswall bash install.sh
```

- `PUBLIC_PORT`：nginx 对外端口（默认 80；改端口时记得安全组放行）
- `BACKEND_PORT`：Drogon 内部端口（默认 8081）
- `MINIO_PORT` / `MINIO_CONSOLE_PORT`：MinIO API / Console（默认 9000 / 9001，均为 127.0.0.1）
- `MINIO_BUCKET`：对象存储 bucket（默认 `campus-wall`）
- `INSTALL_DIR`：安装目录（默认 `/opt/campuswall`）
- `RELEASE_TAG`：GitHub Release 标签（默认 `v1.0.3`）

## 已经手动上传发行包 / MinIO 二进制

如果已经把 `CampusWall-v1.0.3-amd64.tar.gz` 上传到服务器（例如 `/root/CampusWall-v1.0.3-amd64.tar.gz`），可以让安装脚本直接使用本地文件、跳过 GitHub 发行包下载：

```bash
curl -fsSL https://github.com/chuanyuuu/CampusWall/releases/download/v1.0.3/install.sh -o install.sh
sudo LOCAL_ARCHIVE=/root/CampusWall-v1.0.3-amd64.tar.gz bash install.sh
```

- 若同目录还有 `CampusWall-v1.0.3-amd64.tar.gz.sha256`，脚本会自动校验；否则请自行确认压缩包来自官方 GitHub Release，建议同时下载发布页的 `.sha256` 文件。
- 如果 `/usr/local/bin/minio` 还不存在，且已另外下载/编译好 MinIO 二进制，可加 `MINIO_BINARY=/path/to/minio`：
  ```bash
  sudo MINIO_BINARY=/tmp/cw-go-bin/minio LOCAL_ARCHIVE=/root/CampusWall-v1.0.3-amd64.tar.gz bash install.sh
  ```
  （用 `go install` 编译出的二进制也可以；安装脚本只把它拷贝到 `/usr/local/bin/minio`。）
- 如果 `/usr/local/bin/minio` 已存在，脚本会自动跳过 MinIO 下载。
- `LOCAL_ARCHIVE` 只跳过发行包下载；apt 安装 nginx/依赖、解压到 `/opt/campuswall`、生成配置、写入并启动 systemd/nginx 仍会执行。

## 服务器要求

- Ubuntu 24.04 或 26.04（x86_64，glibc ≥ 2.38）；脚本依赖 `apt-get` 与 systemd。
- Ubuntu 22.04 的 glibc 2.35 无法运行本预编译发行包，需要升级系统或自行在服务器上编译源码。
- 建议使用干净的云服务器（脚本会移除 nginx `sites-enabled/default` 并把 80 端口作为本项目入口；若已有其他站点请先自行调整 nginx）。
- 发行包已包含 `libjsoncpp.so.26` 与腾讯云 SES SDK 共享库，安装脚本写入 systemd 的 `LD_LIBRARY_PATH`；其余系统库由 apt 安装（OpenSSL/libcurl/SQLite 等）。

## 安装之后

- 首次注册：浏览器打开 `http://<公网IP>/` → 注册并登录。邮箱验证码当前默认关闭，无需配置腾讯云 SES 即可注册。
- 管理员：登录后可用 SQLite 修改角色（在服务器执行）：

  ```bash
  sudo apt-get install -y sqlite3
  sudo sqlite3 /opt/campuswall/data/campus.db "UPDATE users SET role=2 WHERE username='你的用户名';"
  ```

  然后重新登录使 JWT 中角色生效。
- 查看日志/状态：

  ```bash
  sudo systemctl status campuswall nginx minio-campuswall --no-pager
  sudo journalctl -u campuswall -n 100 --no-pager
  sudo nginx -t
  ```
- 重启/升级：

  ```bash
  # 重新执行安装脚本会更新程序与静态文件，并尽量保留已有 config 与数据库
  curl -fsSL https://github.com/chuanyuuu/CampusWall/releases/download/v1.0.3/install.sh -o install.sh
  sudo bash install.sh
  sudo systemctl restart campuswall
  ```
- 配置备份：`/opt/campuswall/config/config.json`（JWT secret、MinIO 凭据）、`/opt/campuswall/data/campus.db`、`/etc/default/minio-campuswall`（MinIO root 环境变量）、`/var/lib/minio/campus-wall`（对象数据）。
- 绑定域名/HTTPS（可选，安装后执行）：

  ```bash
  sudo apt-get install -y certbot python3-certbot-nginx
  sudo certbot --nginx -d example.com
  ```

  记得让域名 A 记录指向服务器公网 IP，并在云安全组放行 80/443。修改 HTTPS 后前端会继续使用同源 `/api`、`/ws`（WebSocket 自动切换 `wss`）。
- MinIO Console（管理后台）默认只监听 `127.0.0.1:9001`。需要通过 SSH 隧道访问：

  ```bash
  ssh -L 9001:127.0.0.1:9001 ubuntu@<服务器IP>
  ```

  然后本机打开 `http://localhost:9001`，用 `/etc/default/minio-campuswall` 中的 `MINIO_ROOT_USER` / `MINIO_ROOT_PASSWORD` 登录。

## 服务文件

安装脚本会创建：

- `/etc/systemd/system/minio-campuswall.service`
- `/etc/systemd/system/campuswall.service`
- `/etc/systemd/system` 下对应 enable 链接（通过 `systemctl enable`）
- `/etc/nginx/sites-available/campuswall` → `/etc/nginx/sites-enabled/campuswall`
- `/etc/default/minio-campuswall`（权限 600）

## 故障排查

- **安装脚本提示 glibc 版本过低**：发行包只支持 Ubuntu 24.04+ x86_64（glibc ≥2.38）。请使用 Ubuntu 24.04/26.04，或按仓库 `README.md` 在服务器上从源码构建。
- **`/api/forums` 不通**：`sudo systemctl status campuswall nginx minio-campuswall`，`sudo journalctl -u campuswall -n 80 --no-pager`；确认安全组已放行 `PUBLIC_PORT`。
- **图片 404 / 无法上传**：确认 MinIO 服务 active、bucket `campus-wall` 已由后端启动时创建，`/opt/campuswall/lib` 存在且 systemd 有 `LD_LIBRARY_PATH`。`curl -I http://127.0.0.1:9000/campus-wall/` 可检查 MinIO 响应。
- **MinIO 启动失败**：查看 `journalctl -u minio-campuswall -n 80 --no-pager`；确认 `/etc/default/minio-campuswall` 有 `MINIO_ROOT_USER/PASSWORD/VOLUMES/OPTS` 且文件权限 600。
- **80 端口被占用**：`ss -ltnp | grep ':80 '`；本脚本会移除 nginx 默认站点并接管 80，若服务器已有其他服务请先调整或设置 `PUBLIC_PORT`。


## v1.0.3 说明

- 支持发帖上传视频（MP4/WebM/MOV，单个 ≤100MB）与图片（单张 ≤20MB，前端/后端均已放宽）；手机端通过覆盖上传按钮的原生 input 直接唤起文件选择器。
- 新增评论删除：管理员可删除任意评论，帖子作者可删除自己帖子下的任意评论，其他登录用户只能删除自己的评论；删除单条时楼中楼子回复会提升到上一级，回复计数同步更新。
- 安装脚本会把 `config/config.json` 的 `app.client_max_body_size` 设为 `120M`，nginx 使用 `client_max_body_size 120m`；从旧版升级时重新运行 v1.0.3 的 `install.sh` 即可自动更新这两项并保留已有 config/数据库。
- 升级前请备份 `/opt/campuswall/config/config.json`、`/opt/campuswall/data/campus.db` 与 MinIO 数据目录。
