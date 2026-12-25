import { request } from '../core/http.js';

export function login(payload) {
  return request('/api/auth/login', { method: 'POST', body: payload, auth: false });
}

export function register(payload) {
  return request('/api/auth/register', { method: 'POST', body: payload, auth: false });
}

export function logout(refreshToken) {
  return request('/api/auth/logout', {
    method: 'POST',
    body: { refreshToken: refreshToken || '' },
    auth: true,
    retry: true
  });
}

export function sendRegisterEmailCode(email) {
  return request('/api/auth/send-code', { method: 'POST', body: { email: email }, auth: false });
}

export function getAuthConfig() {
  return request('/api/auth/config', { method: 'GET', auth: false, retry: false });
}
