/**
 * 登录态与令牌存储。
 *
 * accessToken 只保存在 sessionStorage（关闭标签页即失效）；
 * refreshToken 根据“记住我”存放在 localStorage 或 sessionStorage。
 * 模块内不直接依赖 Vue，方便在无界面环境下复用与测试。
 */
const KEYS = {
  access: 'cw.accessToken',
  refresh: 'cw.refreshToken',
  user: 'cw.user'
};

const listeners = new Set();

export function decodeJwt(token) {
  try {
    const parts = String(token || '').split('.');
    if (parts.length < 2) return null;
    let payload = parts[1].replace(/-/g, '+').replace(/_/g, '/');
    payload += '='.repeat((4 - (payload.length % 4)) % 4);
    const binary = atob(payload);
    let percent = '';
    for (let i = 0; i < binary.length; i++) {
      percent += '%' + ('00' + binary.charCodeAt(i).toString(16)).slice(-2);
    }
    return JSON.parse(decodeURIComponent(percent));
  } catch (error) {
    return null;
  }
}

export function tokenClaims(token) {
  const payload = decodeJwt(token);
  if (!payload) return null;
  const exp = Number(payload.exp);
  return {
    userId: payload.userId !== undefined ? Number(payload.userId) : null,
    role: payload.role !== undefined ? Number(payload.role) : 0,
    type: payload.type || '',
    exp: Number.isFinite(exp) ? exp * 1000 : 0,
    iat: payload.iat ? Number(payload.iat) * 1000 : 0
  };
}

export function isExpiring(accessToken, skewSeconds = 60) {
  const claims = tokenClaims(accessToken);
  if (!claims || !claims.exp) return true;
  return claims.exp - Date.now() <= skewSeconds * 1000;
}

function readRefreshToken() {
  return localStorage.getItem(KEYS.refresh) || sessionStorage.getItem(KEYS.refresh);
}

function readUser() {
  const raw = localStorage.getItem(KEYS.user) || sessionStorage.getItem(KEYS.user);
  if (!raw) return null;
  try {
    return JSON.parse(raw);
  } catch (error) {
    return null;
  }
}

function buildUser(accessToken, username, previous) {
  const claims = tokenClaims(accessToken) || {};
  const user = Object.assign({}, previous || {});
  if (username) user.username = username;
  if (claims.userId !== null && claims.userId !== undefined) user.userId = claims.userId;
  if (claims.role !== undefined && claims.role !== null) user.role = claims.role;
  return user;
}

export function getSession() {
  const accessToken = sessionStorage.getItem(KEYS.access);
  const refreshToken = readRefreshToken();
  if (!accessToken && !refreshToken) return null;
  const user = buildUser(accessToken, null, readUser() || {});
  return { accessToken: accessToken, refreshToken: refreshToken, user: user };
}

function notify() {
  const session = getSession();
  listeners.forEach((listener) => {
    try {
      listener(session);
    } catch (error) {
      console.error('[CampusWall] auth listener failed', error);
    }
  });
}

export function onAuthChange(listener) {
  listeners.add(listener);
  return function unsubscribe() {
    listeners.delete(listener);
  };
}

export function clearSession() {
  localStorage.removeItem(KEYS.refresh);
  localStorage.removeItem(KEYS.user);
  sessionStorage.removeItem(KEYS.refresh);
  sessionStorage.removeItem(KEYS.user);
  sessionStorage.removeItem(KEYS.access);
  notify();
}

/** 登录/注册成功后保存会话。 */
export function saveSession(options) {
  const accessToken = options.accessToken;
  const refreshToken = options.refreshToken;
  const remember = options.remember !== false;
  const previous = readUser();

  if (!accessToken || !refreshToken) {
    throw new Error('服务器返回的登录凭据不完整');
  }

  const user = buildUser(accessToken, options.username, previous);
  const userJson = JSON.stringify(user);

  localStorage.removeItem(KEYS.refresh);
  localStorage.removeItem(KEYS.user);
  sessionStorage.removeItem(KEYS.refresh);
  sessionStorage.removeItem(KEYS.user);

  sessionStorage.setItem(KEYS.access, accessToken);
  const target = remember ? localStorage : sessionStorage;
  target.setItem(KEYS.refresh, refreshToken);
  target.setItem(KEYS.user, userJson);
  notify();
  return getSession();
}

/** 刷新成功后替换令牌，保持原来的“记住我”策略。 */
export function saveTokens(accessToken, refreshToken) {
  const remember = !!localStorage.getItem(KEYS.refresh);
  const previous = readUser();
  const user = buildUser(accessToken, previous && previous.username, previous);
  const userJson = JSON.stringify(user);

  sessionStorage.setItem(KEYS.access, accessToken);
  localStorage.removeItem(KEYS.refresh);
  localStorage.removeItem(KEYS.user);
  sessionStorage.removeItem(KEYS.refresh);
  sessionStorage.removeItem(KEYS.user);

  const target = remember ? localStorage : sessionStorage;
  target.setItem(KEYS.refresh, refreshToken);
  target.setItem(KEYS.user, userJson);
  notify();
  return getSession();
}

/** 修改用户名后同步本地会话中的显示名，不改变令牌与登录状态。 */
export function updateSessionUsername(username) {
  const previous = readUser() || {};
  previous.username = username;
  const userJson = JSON.stringify(previous);
  if (localStorage.getItem(KEYS.user)) localStorage.setItem(KEYS.user, userJson);
  if (sessionStorage.getItem(KEYS.user)) sessionStorage.setItem(KEYS.user, userJson);
  if (!localStorage.getItem(KEYS.user) && !sessionStorage.getItem(KEYS.user)) {
    sessionStorage.setItem(KEYS.user, userJson);
  }
  notify();
  return getSession();
}

/** 上传/切换头像后同步本地会话中的头像地址。 */
export function updateSessionAvatar(avatarUrl) {
  const previous = readUser() || {};
  previous.avatarUrl = avatarUrl || '';
  const userJson = JSON.stringify(previous);
  if (localStorage.getItem(KEYS.user)) localStorage.setItem(KEYS.user, userJson);
  if (sessionStorage.getItem(KEYS.user)) sessionStorage.setItem(KEYS.user, userJson);
  if (!localStorage.getItem(KEYS.user) && !sessionStorage.getItem(KEYS.user)) {
    sessionStorage.setItem(KEYS.user, userJson);
  }
  notify();
  return getSession();
}

export function getAccessToken() {
  return sessionStorage.getItem(KEYS.access);
}

export function getRefreshToken() {
  return readRefreshToken();
}
