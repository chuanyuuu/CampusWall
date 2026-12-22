const LINK_RE = /(https?:\/\/[^\s<>"']+|\bwww\.[^\s<>"']+)/gi;
const TRAILING_RE = /[),.;:!?\u3001\u3002\uff0c\uff1b\uff1a\uff01\uff1f\uff09\u3011\u300b\u300d\u300f"']+$/;

/** 把文本切成 [{type:'text',text}] / [{type:'link',text,href}] 段，保留原文里的换行。 */
export function splitLinks(text) {
  const raw = String(text === undefined || text === null ? '' : text);
  const parts = [];
  let last = 0;
  LINK_RE.lastIndex = 0;
  let match;
  while ((match = LINK_RE.exec(raw))) {
    const token = match[0];
    const trimmed = token.replace(TRAILING_RE, '');
    if (!trimmed) continue;
    if (match.index > last) parts.push({ type: 'text', text: raw.slice(last, match.index) });
    const href = /^https?:\/\//i.test(trimmed) ? trimmed : 'http://' + trimmed;
    parts.push({ type: 'link', text: trimmed, href: href });
    last = match.index + trimmed.length;
  }
  if (last < raw.length) parts.push({ type: 'text', text: raw.slice(last) });
  return parts;
}

export function firstLink(text) {
  const parts = splitLinks(text);
  for (const part of parts) {
    if (part.type === 'link') return part.href;
  }
  return '';
}

export function hostOf(url) {
  try {
    return new URL(url).host;
  } catch (error) {
    return '';
  }
}
