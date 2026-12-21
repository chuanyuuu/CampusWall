import { ref } from 'vue';

const STORAGE_KEY = 'cw.theme';
const media = window.matchMedia ? window.matchMedia('(prefers-color-scheme: dark)') : null;

function storedTheme() {
  try {
    const value = localStorage.getItem(STORAGE_KEY);
    return value === 'dark' || value === 'light' ? value : '';
  } catch (error) {
    return '';
  }
}

function systemTheme() {
  return media && media.matches ? 'dark' : 'light';
}

function resolveTheme() {
  return storedTheme() || systemTheme();
}

export const currentTheme = ref(resolveTheme());

function applyTheme(theme) {
  document.documentElement.setAttribute('data-theme', theme);
  const meta = document.querySelector('meta[name="theme-color"]');
  if (meta) meta.setAttribute('content', theme === 'dark' ? '#0f1419' : '#1d9bf0');
}

export function initTheme() {
  applyTheme(resolveTheme());
  if (media) {
    const onChange = function () {
      if (storedTheme()) return;
      currentTheme.value = systemTheme();
      applyTheme(currentTheme.value);
    };
    if (media.addEventListener) media.addEventListener('change', onChange);
    else if (media.addListener) media.addListener(onChange);
  }
  window.addEventListener('storage', function (event) {
    if (event.key === STORAGE_KEY) {
      currentTheme.value = resolveTheme();
      applyTheme(currentTheme.value);
    }
  });
}

function storageSave(theme) {
  try { localStorage.setItem(STORAGE_KEY, theme); } catch (error) { /* ignore */ }
}

export function setTheme(theme) {
  const next = theme === 'dark' ? 'dark' : 'light';
  storageSave(next);
  currentTheme.value = next;
  applyTheme(next);
}

export function toggleTheme(event) {
  const next = currentTheme.value === 'dark' ? 'light' : 'dark';
  const reduceMotion = window.matchMedia && window.matchMedia('(prefers-reduced-motion: reduce)').matches;
  storageSave(next);
  currentTheme.value = next;
  if (!document.startViewTransition || reduceMotion) {
    applyTheme(next);
    if (!reduceMotion) {
      document.documentElement.classList.add('theme-fade');
      window.setTimeout(function () { document.documentElement.classList.remove('theme-fade'); }, 620);
    }
    return;
  }
  let x = window.innerWidth / 2;
  let y = window.innerHeight / 2;
  const target = event && event.currentTarget;
  if (target && target.getBoundingClientRect) {
    const rect = target.getBoundingClientRect();
    x = rect.left + rect.width / 2;
    y = rect.top + rect.height / 2;
  }
  const radius = Math.ceil(Math.hypot(Math.max(x, window.innerWidth - x), Math.max(y, window.innerHeight - y)));
  const root = document.documentElement;
  root.style.setProperty('--vt-x', x + 'px');
  root.style.setProperty('--vt-y', y + 'px');
  root.style.setProperty('--vt-r', radius + 'px');
  root.classList.add('theme-vt');
  const transition = document.startViewTransition(function () { applyTheme(next); });
  transition.finished.finally(function () { root.classList.remove('theme-vt'); });
}
