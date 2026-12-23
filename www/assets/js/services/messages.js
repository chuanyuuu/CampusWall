import { request } from '../core/http.js';

export function listConversations() {
  return request('/api/messages/conversations', { method: 'GET', retry: false });
}

export function getConversation(peerId, options) {
  const params = [];
  if (options && options.before) params.push('before=' + encodeURIComponent(options.before));
  if (options && options.limit) params.push('limit=' + encodeURIComponent(options.limit));
  const qs = params.length ? '?' + params.join('&') : '';
  return request('/api/messages/with/' + encodeURIComponent(peerId) + qs, { method: 'GET', retry: false });
}

export function markConversationRead(peerId) {
  return request('/api/messages/read', { method: 'POST', body: { peerId: peerId }, retry: false });
}

export function listNotifications(limit) {
  return request('/api/notifications' + (limit ? '?limit=' + encodeURIComponent(limit) : ''), { method: 'GET', retry: false });
}

export function markNotificationsRead() {
  return request('/api/notifications/read', { method: 'POST', body: {}, retry: false });
}
