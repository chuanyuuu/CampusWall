import { request } from '../core/http.js';

export function getLinkPreview(url) {
  return request('/api/link-preview?url=' + encodeURIComponent(url), {
    method: 'GET',
    auth: false,
    retry: false
  });
}
