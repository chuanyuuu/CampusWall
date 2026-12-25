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

export function uploadAvatar(file) {
  const filename = encodeURIComponent((file && file.name) || 'avatar');
  return request('/api/user/avatar?filename=' + filename, {
    method: 'POST',
    body: file,
    raw: true,
    contentType: (file && file.type) || 'application/octet-stream'
  });
}

export function getUserProfile(userId) {
  return request('/api/users/' + encodeURIComponent(userId));
}

export function searchUsers(keyword) {
  return request('/api/user-search?keyword=' + encodeURIComponent(keyword || ''), {
    method: 'GET',
    auth: false,
    retry: false
  }).then(function (data) {
    return data && Array.isArray(data.users) ? data.users : [];
  });
}

export function toggleFollow(userId) {
  return request('/api/users/' + encodeURIComponent(userId) + '/follow', {
    method: 'POST',
    body: {}
  });
}
