import { request } from '../core/http.js';

/** Upload one image/video to the backend -> MinIO storage. Returns {attachmentId,url,mime,size,filename}. */
export function uploadAttachment(file) {
  const filename = encodeURIComponent((file && file.name) || 'image');
  return request('/api/attachments/upload?filename=' + filename, {
    method: 'POST',
    body: file,
    raw: true,
    contentType: (file && file.type) || 'application/octet-stream',
    auth: true
  });
}

// Backwards-compatible alias for older callers.
export const uploadImage = uploadAttachment;
