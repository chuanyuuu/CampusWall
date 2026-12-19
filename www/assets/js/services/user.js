import { request } from '../core/http.js';

export function getUserDetail(userId) {
  return request('/api/user/' + encodeURIComponent(userId));
}

export function updateUsername(username) {
  return request('/api/user/modify/username', {
    method: 'POST',
    body: { username: username }
  });
}

export function updateBio(bio) {
  return request('/api/user/modify/bio', {
    method: 'POST',
    body: { bio: bio }
  });
}

export function updatePassword(oldPassword, newPassword) {
  return request('/api/user/modify/password', {
    method: 'POST',
    body: { oldPassword: oldPassword, newPassword: newPassword }
  });
}

export function getUserProfile(userId) {
  return request('/api/users/' + encodeURIComponent(userId));
}
