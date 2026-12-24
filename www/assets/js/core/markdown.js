/** 轻量 Markdown 渲染（转义安全，支持标题/粗体/斜体/删除线/行内代码/代码块/引用/列表/链接/图片/自动链接/@提及） */

export function escapeHtml(input) {
  return String(input == null ? '' : input)
    .replace(/&/g, '&amp;')
    .replace(/</g, '&lt;')
    .replace(/>/g, '&gt;')
    .replace(/"/g, '&quot;')
    .replace(/'/g, '&#39;');
}

export function safeUrl(url) {
  const value = String(url || '').trim();
  if (/^(https?:\/\/|mailto:|\/|#|data:image\/)/i.test(value)) return value;
  return '#';
}

function applyOutsideTags(html, fn) {
  return String(html).split(/(<[^>]+>)/g).map(function (part) {
    return part.charAt(0) === '<' ? part : fn(part);
  }).join('');
}

function inline(text) {
  let s = String(text || '');
  // 行内代码先占位，避免内部标记被解析
  const codeSlots = [];
  s = s.replace(/`([^`\n]+)`/g, function (m, code) {
    codeSlots.push('<code>' + code + '</code>');
    return '\u0000' + (codeSlots.length - 1) + '\u0000';
  });
  s = s.replace(/!\[([^\]]*)\]\(([^)\s]+)\)/g, function (m, alt, url) {
    return '<img src="' + safeUrl(url) + '" alt="' + alt + '" loading="lazy" />';
  });
  s = s.replace(/\[([^\]]+)\]\(([^)\s]+)\)/g, function (m, label, url) {
    return '<a href="' + safeUrl(url) + '" target="_blank" rel="noopener noreferrer">' + label + '</a>';
  });
  s = s.replace(/\*\*([^*]+)\*\*/g, '<strong>$1</strong>');
  s = s.replace(/__([^_]+)__/g, '<strong>$1</strong>');
  s = s.replace(/(^|[^*])\*([^*\n]+)\*/g, '$1<em>$2</em>');
  s = s.replace(/~~([^~]+)~~/g, '<del>$1</del>');
  s = applyOutsideTags(s, function (chunk) {
    // 自动链接
    chunk = chunk.replace(/(^|[\s(])((https?:\/\/)[^\s<]+)/g, function (m, pre, url) {
      return pre + '<a href="' + safeUrl(url) + '" target="_blank" rel="noopener noreferrer">' + url + '</a>';
    });
    // @提及
    chunk = chunk.replace(/(^|[\s(])@([\w\u4e00-\u9fff-]{1,24})/g, function (m, pre, name) {
      return pre + '<button type="button" class="mention" data-mention="' + name + '">@' + name + '</button>';
    });
    return chunk;
  });
  s = s.replace(/\u0000(\d+)\u0000/g, function (m, i) { return codeSlots[Number(i)] || ''; });
  return s;
}

export function renderMarkdown(input) {
  const src = escapeHtml(String(input == null ? '' : input)).replace(/\r\n/g, '\n');
  const lines = src.split('\n');
  let html = '';
  let i = 0;
  while (i < lines.length) {
    const line = lines[i];
    if (/^```/.test(line)) {
      const lang = line.slice(3).trim().split(/\s+/)[0] || '';
      let code = '';
      i += 1;
      while (i < lines.length && !/^```/.test(lines[i])) { code += lines[i] + '\n'; i += 1; }
      i += 1;
      html += '<pre><code' + (lang ? ' class="lang-' + lang.replace(/[^\w-]/g, '') + '"' : '') + '>' + code.replace(/\n$/, '') + '</code></pre>';
      continue;
    }
    const heading = /^(#{1,3})\s+(.*)$/.exec(line);
    if (heading) {
      const level = heading[1].length;
      html += '<h' + level + '>' + inline(heading[2]) + '</h' + level + '>';
      i += 1;
      continue;
    }
    if (/^(-{3,}|\*{3,})$/.test(line.trim())) { html += '<hr />'; i += 1; continue; }
    if (/^>\s?/.test(line)) {
      const buf = [];
      while (i < lines.length && /^>\s?/.test(lines[i])) { buf.push(lines[i].replace(/^>\s?/, '')); i += 1; }
      html += '<blockquote>' + inline(buf.join('\n')).replace(/\n/g, '<br />') + '</blockquote>';
      continue;
    }
    if (/^\s*[-*+]\s+/.test(line)) {
      let items = '';
      while (i < lines.length && /^\s*[-*+]\s+/.test(lines[i])) {
        items += '<li>' + inline(lines[i].replace(/^\s*[-*+]\s+/, '')) + '</li>'; i += 1;
      }
      html += '<ul>' + items + '</ul>';
      continue;
    }
    if (/^\s*\d+[.)]\s+/.test(line)) {
      let items = '';
      while (i < lines.length && /^\s*\d+[.)]\s+/.test(lines[i])) {
        items += '<li>' + inline(lines[i].replace(/^\s*\d+[.)]\s+/, '')) + '</li>'; i += 1;
      }
      html += '<ol>' + items + '</ol>';
      continue;
    }
    if (line.trim() === '') { i += 1; continue; }
    const buf = [];
    while (i < lines.length && lines[i].trim() !== '' && !/^(```|#{1,3}\s|>\s?|\s*[-*+]\s+|\s*\d+[.)]\s+|-{3,})/.test(lines[i])) {
      buf.push(lines[i]); i += 1;
    }
    html += '<p>' + inline(buf.join('\n')).replace(/\n/g, '<br />') + '</p>';
  }
  return html;
}
