#!/usr/bin/env bash
# CampusWall cloud installer for Ubuntu 24.04+ x86_64 (glibc >= 2.38)
# Installs nginx + MinIO Community, downloads the GitHub release bundle,
# generates config/secrets, and enables systemd services.
#
# Usage:
#   curl -fsSL https://github.com/chuanyuuu/CampusWall/releases/download/v1.0.3/install.sh -o install.sh
#   sudo bash install.sh
#
# Optional overrides:
#   PUBLIC_PORT=80 BACKEND_PORT=8081 MINIO_PORT=9000 MINIO_CONSOLE_PORT=9001 \
#   MINIO_BUCKET=campus-wall INSTALL_DIR=/opt/campuswall RELEASE_TAG=v1.0.3
#
# Already uploaded the release archive / MinIO binary by hand? Use local files:
#   sudo LOCAL_ARCHIVE=/path/CampusWall-v1.0.3-amd64.tar.gz bash install.sh
#   sudo MINIO_BINARY=/path/minio LOCAL_ARCHIVE=/path/CampusWall-v1.0.3-amd64.tar.gz bash install.sh
# LOCAL_ARCHIVE skips the GitHub release-asset download; MINIO_BINARY is used only
# when /usr/local/bin/minio does not exist yet (a go-installed binary works too).

set -euo pipefail

RELEASE_TAG="${RELEASE_TAG:-v1.0.3}"
REPO="${REPO:-chuanyuuu/CampusWall}"
INSTALL_DIR="${INSTALL_DIR:-/opt/campuswall}"
PUBLIC_PORT="${PUBLIC_PORT:-80}"
BACKEND_PORT="${BACKEND_PORT:-8081}"
MINIO_PORT="${MINIO_PORT:-9000}"
MINIO_CONSOLE_PORT="${MINIO_CONSOLE_PORT:-9001}"
MINIO_BUCKET="${MINIO_BUCKET:-campus-wall}"
LOCAL_ARCHIVE="${LOCAL_ARCHIVE:-}"
MINIO_BINARY="${MINIO_BINARY:-}"
ASSET_NAME="CampusWall-${RELEASE_TAG}-amd64.tar.gz"
MINIO_VERSION="RELEASE.2025-09-07T16-13-09Z"
MINIO_URL="${MINIO_URL:-https://github.com/minio/minio/releases/download/${MINIO_VERSION}/minio.linux-amd64.${MINIO_VERSION}}"
MINIO_SHA256="${MINIO_SHA256:-7c5bd8512c6e966455b1d198209358b2d191c77a83ab377c4073281065fb855f}"
CONFIG_DIR="${INSTALL_DIR}/config"
CONFIG_PATH="${CONFIG_DIR}/config.json"
ENV_FILE="/etc/default/minio-campuswall"

log()  { printf '[CampusWall] %s\n' "$*"; }
fail() { printf '[CampusWall] ERROR: %s\n' "$*" >&2; exit 1; }

[[ "${EUID}" -eq 0 ]] || fail "请使用 root 运行：sudo bash install.sh"
command -v apt-get >/dev/null 2>&1 || fail "本脚本面向 Ubuntu/Debian（需要 apt-get）"
command -v systemctl >/dev/null 2>&1 || fail "未找到 systemd（需要在常规云服务器 Linux 上运行）"
[[ "$(uname -m)" == "x86_64" ]] || fail "发行包目前是 linux-amd64（x86_64）"
for port_var in PUBLIC_PORT BACKEND_PORT MINIO_PORT MINIO_CONSOLE_PORT; do
  [[ "${!port_var}" =~ ^[0-9]+$ ]] || fail "$port_var 必须是数字端口"
done
[[ "$MINIO_BUCKET" =~ ^[a-z0-9][a-z0-9.-]{1,61}[a-z0-9]$ ]] || fail "MINIO_BUCKET 不是合法的 S3 bucket 名称"
[[ "$INSTALL_DIR" =~ ^/[A-Za-z0-9._/-]+$ ]] || fail "INSTALL_DIR 必须是绝对路径且不含空格"

GLIBC_VERSION="$(getconf GNU_LIBC_VERSION | awk '{print $2}')"
if ! dpkg --compare-versions "$GLIBC_VERSION" ge 2.38; then
  fail "预编译发行包需要 glibc >= 2.38（建议 Ubuntu 24.04 或 26.04 x86_64），当前为 $GLIBC_VERSION"
fi

log "安装系统依赖与 nginx ..."
export DEBIAN_FRONTEND=noninteractive
apt-get update -y
apt-get install -y --no-install-recommends \
  nginx ca-certificates curl openssl python3 \
  libssl-dev libcurl4-openssl-dev libsqlite3-dev libuuid1 zlib1g libzstd1

log "安装 MinIO Community ${MINIO_VERSION} ..."
if [[ ! -x /usr/local/bin/minio ]]; then
  if [[ -n "$MINIO_BINARY" ]]; then
    [[ -f "$MINIO_BINARY" ]] || fail "MINIO_BINARY 不存在：$MINIO_BINARY"
    log "使用本地 MinIO 二进制：${MINIO_BINARY}"
    install -m 755 "$MINIO_BINARY" /usr/local/bin/minio
  else
    curl -fL --retry 3 --retry-delay 2 --silent --show-error --connect-timeout 20 --speed-time 30 --speed-limit 1024 -o /tmp/minio.install "$MINIO_URL"
    echo "${MINIO_SHA256}  /tmp/minio.install" | sha256sum -c -
    install -m 755 /tmp/minio.install /usr/local/bin/minio
    rm -f /tmp/minio.install
  fi
fi
if ! id -u minio-user >/dev/null 2>&1; then
  useradd --system --no-create-home --shell /usr/sbin/nologin minio-user
fi
install -d -o minio-user -g minio-user /var/lib/minio/campus-wall

log "准备发行包 ${RELEASE_TAG} ..."
TMPDIR_CW="$(mktemp -d)"
trap 'rm -rf "$TMPDIR_CW"' EXIT
if [[ -n "$LOCAL_ARCHIVE" ]]; then
  [[ -f "$LOCAL_ARCHIVE" ]] || fail "LOCAL_ARCHIVE 不存在：$LOCAL_ARCHIVE"
  cp "$LOCAL_ARCHIVE" "${TMPDIR_CW}/${ASSET_NAME}"
  if [[ -f "${LOCAL_ARCHIVE}.sha256" ]]; then
    cp "${LOCAL_ARCHIVE}.sha256" "${TMPDIR_CW}/${ASSET_NAME}.sha256"
    (cd "$TMPDIR_CW" && sha256sum -c "${ASSET_NAME}.sha256")
  else
    log "未找到 ${LOCAL_ARCHIVE}.sha256；跳过自动校验，请确认发行包来源，建议保留同目录 .sha256 文件或从 GitHub Release 重新下载"
  fi
  log "使用本地上传的发行包：${LOCAL_ARCHIVE}"
else
  ASSET_URL="https://github.com/${REPO}/releases/download/${RELEASE_TAG}/${ASSET_NAME}"
  curl -fL --retry 3 --retry-delay 2 --silent --show-error --connect-timeout 20 --speed-time 30 --speed-limit 1024 -o "${TMPDIR_CW}/${ASSET_NAME}" "$ASSET_URL"
  curl -fL --retry 3 --retry-delay 2 --silent --show-error --connect-timeout 20 --speed-time 30 --speed-limit 1024 -o "${TMPDIR_CW}/${ASSET_NAME}.sha256" "${ASSET_URL}.sha256"
  (cd "$TMPDIR_CW" && sha256sum -c "${ASSET_NAME}.sha256")
fi
mkdir -p "${TMPDIR_CW}/unpack"
tar -xzf "${TMPDIR_CW}/${ASSET_NAME}" -C "${TMPDIR_CW}/unpack"
SRC_DIR="$(find "${TMPDIR_CW}/unpack" -mindepth 1 -maxdepth 1 -type d | head -n 1)"
[[ -n "$SRC_DIR" && -x "${SRC_DIR}/campuswall" && -d "${SRC_DIR}/www" && -f "${SRC_DIR}/config/config.example.json" ]] \
  || fail "发行包内容不完整（缺少 campuswall/www/config.example.json）"

log "安装程序文件到 ${INSTALL_DIR}（保留已有 config.json 与数据） ..."
if ! id -u campuswall >/dev/null 2>&1; then
  useradd --system --home-dir "$INSTALL_DIR" --shell /usr/sbin/nologin campuswall
fi
install -d -o campuswall -g campuswall "$INSTALL_DIR" "${INSTALL_DIR}/data" "$CONFIG_DIR"
cp -a "${SRC_DIR}/." "${INSTALL_DIR}/"
chown -R campuswall:campuswall "$INSTALL_DIR"
chmod 755 "${INSTALL_DIR}/campuswall"

# 初始化 config.json 与 /etc/default/minio-campuswall（幂等：尽量沿用已有凭据）。
log "生成配置、JWT secret 与 MinIO 凭据 ..."
export CW_INSTALL_DIR="$INSTALL_DIR" CW_CONFIG_PATH="$CONFIG_PATH" CW_ENV_FILE="$ENV_FILE"
export CW_BACKEND_PORT="$BACKEND_PORT" CW_MINIO_PORT="$MINIO_PORT" CW_MINIO_CONSOLE_PORT="$MINIO_CONSOLE_PORT"
export CW_MINIO_BUCKET="$MINIO_BUCKET"
python3 - <<'PY'
import json, os, re, secrets
from pathlib import Path

config_path = Path(os.environ['CW_CONFIG_PATH'])
env_path = Path(os.environ['CW_ENV_FILE'])
install_dir = os.environ['CW_INSTALL_DIR']

def read_env(path):
    values = {}
    if path.exists():
        for line in path.read_text(encoding='utf-8', errors='ignore').splitlines():
            line = line.strip()
            if not line or line.startswith('#') or '=' not in line:
                continue
            key, value = line.split('=', 1)
            values[key.strip()] = value.strip().strip('"').strip("'")
    return values

old_env = read_env(env_path)
if config_path.exists():
    cfg = json.loads(config_path.read_text(encoding='utf-8'))
else:
    example = Path(install_dir) / 'config' / 'config.example.json'
    cfg = json.loads(example.read_text(encoding='utf-8'))

custom = cfg.setdefault('custom_config', {})
jwt = custom.setdefault('jwt', {})
if not jwt.get('secret') or jwt.get('secret') == 'CHANGE_ME_TO_A_STRONG_RANDOM_STRING':
    jwt['secret'] = secrets.token_hex(32)
jwt.setdefault('issuer', 'campus-wall')

auth = custom.setdefault('auth', {})
auth.setdefault('requireEmailCode', False)

minio = custom.setdefault('minio', {})
access_key = old_env.get('MINIO_ROOT_USER') or minio.get('access_key') or ''
secret_key = old_env.get('MINIO_ROOT_PASSWORD') or minio.get('secret_key') or ''
if not access_key or access_key in ('REPLACE_WITH_MINIO_ACCESS_KEY',):
    access_key = 'campuswall' + secrets.token_hex(4)
if not secret_key or secret_key in ('REPLACE_WITH_MINIO_SECRET_KEY',):
    secret_key = secrets.token_hex(24)
minio.update({
    'endpoint': f"127.0.0.1:{os.environ['CW_MINIO_PORT']}",
    'access_key': access_key,
    'secret_key': secret_key,
    'bucket': os.environ['CW_MINIO_BUCKET'],
    'use_https': False,
    'base_url': '/files/',
})

cfg.setdefault('listeners', [{}])[0].update({
    'address': '127.0.0.1',
    'port': int(os.environ['CW_BACKEND_PORT']),
    'https': False,
})
custom.setdefault('db', {})['sqlite_path'] = str(Path(install_dir) / 'data' / 'campus.db')
cfg.setdefault('app', {})['client_max_body_size'] = '120M'

config_path.write_text(json.dumps(cfg, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
os.chmod(config_path, 0o600)

env_lines = [
    f'MINIO_ROOT_USER={access_key}',
    f'MINIO_ROOT_PASSWORD={secret_key}',
    'MINIO_VOLUMES=/var/lib/minio/campus-wall',
    f'MINIO_OPTS="--address 127.0.0.1:{os.environ["CW_MINIO_PORT"]} --console-address 127.0.0.1:{os.environ["CW_MINIO_CONSOLE_PORT"]}"',
]
env_path.write_text('\n'.join(env_lines) + '\n', encoding='utf-8')
os.chmod(env_path, 0o600)
print('[CampusWall] config.json + /etc/default/minio-campuswall prepared')
PY
chown campuswall:campuswall "$CONFIG_PATH"
chmod 600 "$CONFIG_PATH"

log "写入 systemd 服务 ..."
cat > /etc/systemd/system/minio-campuswall.service <<EOF
[Unit]
Description=CampusWall MinIO object storage
After=network.target

[Service]
Type=simple
User=minio-user
Group=minio-user
EnvironmentFile=${ENV_FILE}
ExecStart=/usr/local/bin/minio server \$MINIO_OPTS \$MINIO_VOLUMES
Restart=on-failure
RestartSec=2
LimitNOFILE=65536

[Install]
WantedBy=multi-user.target
EOF
cat > /etc/systemd/system/campuswall.service <<EOF
[Unit]
Description=CampusWall Drogon backend
After=network.target minio-campuswall.service
Wants=minio-campuswall.service

[Service]
Type=simple
User=campuswall
Group=campuswall
WorkingDirectory=${INSTALL_DIR}
Environment=LD_LIBRARY_PATH=${INSTALL_DIR}/lib
ExecStart=${INSTALL_DIR}/campuswall
Restart=on-failure
RestartSec=2

[Install]
WantedBy=multi-user.target
EOF

log "写入 nginx 站点配置（公网端口 ${PUBLIC_PORT}） ..."
cat > /etc/nginx/sites-available/campuswall <<EOF
upstream campuswall_backend {
    server 127.0.0.1:${BACKEND_PORT};
    keepalive 16;
}
upstream campuswall_minio {
    server 127.0.0.1:${MINIO_PORT};
    keepalive 8;
}
map \$http_upgrade \$connection_upgrade {
    default upgrade;
    '' close;
}
server {
    listen ${PUBLIC_PORT} default_server;
    server_name _;

    client_max_body_size 120m;
    client_body_timeout 60s;

    location ^~ /files/ {
        limit_except GET HEAD { deny all; }
        proxy_pass http://campuswall_minio/${MINIO_BUCKET}/;
        proxy_http_version 1.1;
        proxy_set_header Host 127.0.0.1:${MINIO_PORT};
        proxy_set_header Connection "";
        add_header Cache-Control "public, max-age=2592000, immutable" always;
    }
    location = /ws {
        proxy_pass http://campuswall_backend;
        proxy_http_version 1.1;
        proxy_set_header Upgrade \$http_upgrade;
        proxy_set_header Connection \$connection_upgrade;
        proxy_set_header Host \$host;
        proxy_set_header X-Real-IP \$remote_addr;
        proxy_set_header X-Forwarded-For \$proxy_add_x_forwarded_for;
        proxy_set_header X-Forwarded-Proto \$scheme;
        proxy_read_timeout 3600s;
        proxy_send_timeout 3600s;
        proxy_buffering off;
    }
    location /api/ {
        proxy_pass http://campuswall_backend;
        proxy_http_version 1.1;
        proxy_set_header Host \$host;
        proxy_set_header X-Real-IP \$remote_addr;
        proxy_set_header X-Forwarded-For \$proxy_add_x_forwarded_for;
        proxy_set_header X-Forwarded-Proto \$scheme;
        proxy_read_timeout 60s;
    }
    location / {
        proxy_pass http://campuswall_backend;
        proxy_http_version 1.1;
        proxy_set_header Host \$host;
        proxy_set_header X-Real-IP \$remote_addr;
        proxy_set_header X-Forwarded-For \$proxy_add_x_forwarded_for;
        proxy_set_header X-Forwarded-Proto \$scheme;
    }
}
EOF
ln -sfn /etc/nginx/sites-available/campuswall /etc/nginx/sites-enabled/campuswall
rm -f /etc/nginx/sites-enabled/default
nginx -t

log "启用并启动服务 ..."
systemctl daemon-reload
systemctl enable minio-campuswall.service campuswall.service nginx.service
systemctl restart minio-campuswall.service
sleep 2
systemctl restart campuswall.service
systemctl restart nginx.service

OK=0
for _ in $(seq 1 30); do
  if curl -fsS --max-time 3 "http://127.0.0.1:${PUBLIC_PORT}/api/forums" >/dev/null 2>&1; then
    OK=1
    break
  fi
  sleep 1
done
if [[ "$OK" -ne 1 ]]; then
  echo '[CampusWall] 服务未在预期时间就绪，请检查以下日志：' >&2
  systemctl status minio-campuswall campuswall nginx --no-pager -l >&2 || true
  journalctl -u campuswall -u minio-campuswall -n 80 --no-pager >&2 || true
  exit 1
fi

# 检查预编译二进制用到的库是否都能解析（bundled lib + 系统库）
if LD_LIBRARY_PATH="${INSTALL_DIR}/lib" ldd "${INSTALL_DIR}/campuswall" 2>/dev/null | grep -q 'not found'; then
  echo '[CampusWall] 警告：部分动态库缺失，请检查 ldd 输出：' >&2
  LD_LIBRARY_PATH="${INSTALL_DIR}/lib" ldd "${INSTALL_DIR}/campuswall" | grep 'not found' >&2 || true
fi

PUBLIC_IP="$(curl -fsS --max-time 3 https://api.ipify.org 2>/dev/null || true)"
log "安装完成。"
log "访问地址：http://${PUBLIC_IP:-<服务器公网IP>}:${PUBLIC_PORT}/"
log "请在云服务器安全组中放行 TCP ${PUBLIC_PORT}；8081/9000/9001 仅监听 127.0.0.1，无需放行。"
log "注册邮箱验证码默认关闭（custom_config.auth.requireEmailCode=false）。"
log "常用命令：systemctl status campuswall nginx minio-campuswall"
log "          journalctl -u campuswall -n 100 --no-pager"
log "配置文件：${CONFIG_PATH}（请备份，含 JWT/MinIO 密钥）"
