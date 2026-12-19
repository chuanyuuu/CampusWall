export function initialOf(text) {
  const chars = Array.from(String(text || '').trim());
  return chars.length ? chars[0].toUpperCase() : '墙';
}

/** 根据名字稳定生成头像配色，避免所有人都是一样的蓝色。 */
export function avatarTone(text) {
  const value = String(text || '');
  let hash = 0;
  for (let index = 0; index < value.length; index++) {
    hash = (hash * 31 + value.charCodeAt(index)) >>> 0;
  }
  return hash % 6;
}

export function timeAgo(value) {
  if (!value) return '';
  const number = Number(value);
  if (!Number.isFinite(number) || number <= 0) return '';
  const ms = number < 1e12 ? number * 1000 : number;
  const diff = Date.now() - ms;
  if (diff < 60 * 1000) return '刚刚';
  if (diff < 3600 * 1000) return Math.floor(diff / 60000) + ' 分钟前';
  if (diff < 24 * 3600 * 1000) return Math.floor(diff / 3600000) + ' 小时前';
  if (diff < 7 * 24 * 3600 * 1000) return Math.floor(diff / 86400000) + ' 天前';
  const date = new Date(ms);
  return date.getFullYear() + '-' +
    String(date.getMonth() + 1).padStart(2, '0') + '-' +
    String(date.getDate()).padStart(2, '0');
}

export function formatDateTime(value) {
  if (!value) return '';
  const number = Number(value);
  if (!Number.isFinite(number) || number <= 0) return '';
  const ms = number < 1e12 ? number * 1000 : number;
  const date = new Date(ms);
  return date.getFullYear() + '-' +
    String(date.getMonth() + 1).padStart(2, '0') + '-' +
    String(date.getDate()).padStart(2, '0') + ' ' +
    String(date.getHours()).padStart(2, '0') + ':' +
    String(date.getMinutes()).padStart(2, '0');
}

export function roleLabel(role) {
  if (Number(role) === 2) return '管理员';
  if (Number(role) === 1) return '版主';
  return '普通用户';
}

export function displayName(session) {
  if (session && session.user && session.user.username) return session.user.username;
  if (session && session.user && session.user.userId) return '用户 ' + session.user.userId;
  return '同学';
}

export function debounce(fn, wait = 300) {
  let timer = null;
  const wrapped = function () {
    const args = arguments;
    window.clearTimeout(timer);
    timer = window.setTimeout(function () { fn.apply(null, args); }, wait);
  };
  wrapped.cancel = function () { window.clearTimeout(timer); };
  return wrapped;
}

/** 去掉正文里的 attachment:id 占位符（附件通过附件区展示）。 */
export function stripAttachmentTokens(content) {
  return String(content || '')
    .replace(/attachment:\d+/g, '')
    .replace(/[ \t]+\n/g, '\n')
    .replace(/\n{3,}/g, '\n\n')
    .trim();
}
