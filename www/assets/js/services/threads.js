import { request } from '../core/http.js';

function buildQuery(params) {
  const query = new URLSearchParams();
  Object.keys(params).forEach(function (key) {
    const value = params[key];
    if (value !== undefined && value !== null && value !== '') query.set(key, String(value));
  });
  const text = query.toString();
  return text ? '?' + text : '';
}

function threadList(data) {
  return data && Array.isArray(data.threads) ? data.threads : [];
}

function replyList(data) {
  return data && Array.isArray(data.replies) ? data.replies : [];
}

function cursorParams(cursor, limit) {
  const params = { limit: limit };
  if (cursor && cursor.createdAt !== undefined && cursor.id !== undefined) {
    params.cursorTime = cursor.createdAt;
    params.cursorId = cursor.id;
  }
  return params;
}

export function listThreads(options = {}) {
  const params = cursorParams(options.cursor, options.limit || 10);
  if (options.forumId !== undefined && options.forumId !== null && Number(options.forumId) > 0) {
    params.forumId = options.forumId;
  }
  return request('/api/threads' + buildQuery(params)).then(threadList);
}

export function searchThreads(keyword, options = {}) {
  const params = cursorParams(options.cursor, options.limit || 10);
  params.keyword = String(keyword || '').trim();
  return request('/api/threads/search' + buildQuery(params)).then(threadList);
}

export function getThread(id) {
  return request('/api/threads/' + encodeURIComponent(id));
}

export function createThread(payload) {
  return request('/api/threads', { method: 'POST', body: payload, auth: true });
}

export function deleteThread(id) {
  return request('/api/threads/delete/' + encodeURIComponent(id), { method: 'POST', auth: true });
}

export function toggleLike(id) {
  return request('/api/threads/' + encodeURIComponent(id) + '/like', { method: 'POST', auth: true });
}

export function toggleFavorite(id) {
  return request('/api/threads/' + encodeURIComponent(id) + '/favorite', { method: 'POST', auth: true });
}

export function listReplies(threadId, options = {}) {
  const params = cursorParams(options.cursor, options.limit || 50);
  return request('/api/threads/' + encodeURIComponent(threadId) + '/replies' + buildQuery(params)).then(replyList);
}

export function createReply(threadId, payload) {
  return request('/api/threads/' + encodeURIComponent(threadId) + '/replies', {
    method: 'POST',
    body: payload,
    auth: true
  });
}

export function deleteReply(replyId) {
  return request('/api/replies/delete/' + encodeURIComponent(replyId), { method: 'POST', auth: true });
}

export function listMyThreads(options = {}) {
  return request('/api/threads/me' + buildQuery(cursorParams(options.cursor, options.limit || 10))).then(threadList);
}

export function listMyLikes(options = {}) {
  return request('/api/threads/me/likes' + buildQuery(cursorParams(options.cursor, options.limit || 10))).then(threadList);
}

export function listMyFavorites(options = {}) {
  return request('/api/threads/me/favorites' + buildQuery(cursorParams(options.cursor, options.limit || 10))).then(threadList);
}

export function listUserThreads(userId, options = {}) {
  return request('/api/users/' + encodeURIComponent(userId) + '/threads' + buildQuery(cursorParams(options.cursor, options.limit || 10))).then(threadList);
}

export function listUserLikes(userId, options = {}) {
  return request('/api/users/' + encodeURIComponent(userId) + '/likes' + buildQuery(cursorParams(options.cursor, options.limit || 10))).then(threadList);
}

export function listUserFavorites(userId, options = {}) {
  return request('/api/users/' + encodeURIComponent(userId) + '/favorites' + buildQuery(cursorParams(options.cursor, options.limit || 10))).then(threadList);
}
