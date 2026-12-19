/**
 * 极简 hash 路由：不依赖服务器 rewrite，静态托管也能正常刷新。
 */
import { reactive } from 'vue';

export function parseLocation() {
  let raw = location.hash.replace(/^#/, '');
  if (!raw) raw = '/';
  const index = raw.indexOf('?');
  let path = index >= 0 ? raw.slice(0, index) : raw;
  const queryString = index >= 0 ? raw.slice(index + 1) : '';
  const query = {};
  new URLSearchParams(queryString).forEach(function (value, key) {
    query[key] = value;
  });
  if (path.length > 1 && path.endsWith('/')) path = path.slice(0, -1);
  if (!path.startsWith('/')) path = '/' + path;
  return { path: path, query: query };
}

export const route = reactive(parseLocation());

export function navigate(path, query) {
  let hash = '#' + path;
  const params = new URLSearchParams();
  if (query) {
    Object.keys(query).forEach(function (key) {
      const value = query[key];
      if (value !== undefined && value !== null && value !== '') params.set(key, value);
    });
  }
  const qs = params.toString();
  if (qs) hash += '?' + qs;
  if (location.hash === hash) {
    Object.assign(route, parseLocation());
    window.scrollTo(0, 0);
  } else {
    location.hash = hash;
  }
}

export function initRouter() {
  window.addEventListener('hashchange', function () {
    Object.assign(route, parseLocation());
    window.scrollTo(0, 0);
  });
}
