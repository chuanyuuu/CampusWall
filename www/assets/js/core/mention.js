/** @ 提及相关的小工具 */

export function findMentionTrigger(text, cursor) {
  const value = String(text || '');
  const pos = typeof cursor === 'number' ? cursor : value.length;
  const before = value.slice(0, pos);
  const m = /(?:^|[\s(（\[【、,，])@([^\s@，。,.!?！？]{0,24})$/.exec(before);
  if (!m) return null;
  const query = m[1];
  return { start: pos - query.length - 1, query: query };
}

export function insertMention(text, start, cursor, username) {
  const value = String(text || '');
  const before = value.slice(0, start);
  const after = value.slice(cursor);
  const inserted = '@' + username + ' ';
  return { text: before + inserted + after, cursor: before.length + inserted.length };
}

export function splitMentions(text) {
  const raw = String(text || '');
  const re = /(^|[\s(（\[【、])@([A-Za-z0-9_\u4e00-\u9fff-]{1,24})/g;
  const parts = [];
  let last = 0;
  let m;
  while ((m = re.exec(raw))) {
    const at = m.index + m[1].length;
    if (at > last) parts.push({ type: 'text', text: raw.slice(last, at) });
    parts.push({ type: 'mention', text: '@' + m[2], name: m[2] });
    last = at + 1 + m[2].length;
  }
  if (last < raw.length) parts.push({ type: 'text', text: raw.slice(last) });
  return parts;
}
