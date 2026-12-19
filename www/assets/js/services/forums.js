import { request } from '../core/http.js';

export function listForums() {
  return request('/api/forums', { method: 'GET', auth: false }).then(function (data) {
    return data && Array.isArray(data.forums) ? data.forums : [];
  });
}

export function createForum(payload) {
  return request('/api/forums', { method: 'POST', body: payload, auth: true });
}

export function deleteForum(forumId) {
  return request('/api/forums/' + encodeURIComponent(forumId), { method: 'DELETE', auth: true });
}
