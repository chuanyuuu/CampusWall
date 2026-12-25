/**
 * HTTP 请求封装：自动附带 Bearer Token、临期刷新、401 重试。
 */
import {
  getAccessToken,
  getRefreshToken,
  isExpiring,
  saveTokens,
  clearSession
} from './storage.js';

const rawBase = window.CAMPUSWALL_API_BASE || (location.protocol === 'file:' ? 'http://127.0.0.1:8080' : '');
export const API_BASE = String(rawBase).replace(/\/+$/, '');

export class ApiError extends Error {
  constructor(message, status = 0, payload = null) {
    super(message);
    this.name = 'ApiError';
    this.status = status;
    this.payload = payload;
  }
}

function defaultMessage(status) {
  if (status === 400) return '请求参数有误';
  if (status === 401) return '登录已过期，请重新登录';
  if (status === 403) return '没有操作权限';
  if (status === 404) return '接口不存在或资源不存在';
  if (status === 413) return '文件过大，超出服务器上传限制';
  if (status === 409) return '数据冲突，请稍后重试';
  if (status >= 500) return '服务器开小差了，请稍后再试';
  return '网络请求失败，请稍后再试';
}

async function parseBody(response) {
  const text = await response.text();
  if (!text) return {};
  try {
    return JSON.parse(text);
  } catch (error) {
    return { message: text.slice(0, 200) };
  }
}

let refreshPromise = null;

export function refreshSession() {
  if (refreshPromise) return refreshPromise;
  const refreshToken = getRefreshToken();
  if (!refreshToken) {
    return Promise.reject(new ApiError('没有可用的刷新令牌，请重新登录', 401, null));
  }

  refreshPromise = (async function () {
    const headers = {
      Accept: 'application/json',
      'Content-Type': 'application/json'
    };
    const accessToken = getAccessToken();
    if (accessToken) headers.Authorization = 'Bearer ' + accessToken;

    let response;
    try {
      response = await fetch(API_BASE + '/api/auth/refresh', {
        method: 'POST',
        headers: headers,
        body: JSON.stringify({ refreshToken: refreshToken }),
        credentials: 'same-origin',
        cache: 'no-store'
      });
    } catch (error) {
      throw new ApiError('无法连接服务器，请确认后端服务已启动', 0, null);
    }

    const data = await parseBody(response);
    if (!response.ok || !data.accessToken || !data.refreshToken) {
      throw new ApiError((data && data.message) || defaultMessage(response.status || 401), response.status || 401, data);
    }

    saveTokens(data.accessToken, data.refreshToken);
    return data;
  })().finally(function () {
    refreshPromise = null;
  });

  return refreshPromise;
}

export async function request(path, options) {
  options = options || {};
  const method = options.method || 'GET';
  const auth = options.auth !== false;
  const retry = options.retry !== false;
  const body = options.body;
  const raw = options.raw === true;

  let accessToken = getAccessToken();
  if (auth && accessToken && getRefreshToken() && isExpiring(accessToken, 60)) {
    try {
      await refreshSession();
      accessToken = getAccessToken();
    } catch (error) {
      /* 刷新失败时继续原请求，交给 401 分支统一处理 */
    }
  }

  const headers = Object.assign({ Accept: 'application/json' }, options.headers || {});
  if (body !== undefined && !raw) headers['Content-Type'] = 'application/json';
  if (raw && options.contentType) headers['Content-Type'] = options.contentType;
  if (auth && accessToken) headers.Authorization = 'Bearer ' + accessToken;

  let response;
  try {
    response = await fetch(API_BASE + path, {
      method: method,
      headers: headers,
      body: body !== undefined ? (raw ? body : JSON.stringify(body)) : undefined,
      credentials: 'same-origin',
      cache: 'no-store'
    });
  } catch (error) {
    throw new ApiError('无法连接服务器，请确认后端服务已启动', 0, null);
  }

  if (response.status === 401 && auth && retry && getRefreshToken()) {
    try {
      await refreshSession();
      return request(path, { method: method, body: body, auth: auth, retry: false, headers: options.headers, raw: raw, contentType: options.contentType });
    } catch (error) {
      clearSession();
      throw new ApiError('登录已过期，请重新登录', 401, null);
    }
  }

  const data = await parseBody(response);
  if (response.status === 413) {
    throw new ApiError('文件过大，超出服务器上传限制（请检查 nginx 与后端上传限制）', 413, data);
  }
  if (!response.ok) {
    const message = data && (data.message || data.error);
    throw new ApiError(message || defaultMessage(response.status), response.status, data);
  }
  return data;
}
