import { reactive } from 'vue';
import { getSession, onAuthChange, clearSession } from './storage.js';
import { logout } from '../services/auth.js';
import { navigate, route } from './router.js';

export const appState = reactive({
  session: getSession(),
  toasts: [],
  sheetOpen: false
});

let toastId = 0;

export function showToast(message, type = 'info', timeout = 3200) {
  const id = ++toastId;
  appState.toasts.push({ id: id, message: message, type: type });
  const wait = timeout === undefined ? 3200 : timeout;
  if (wait > 0) {
    window.setTimeout(function () { dismissToast(id); }, wait);
  }
}

export function dismissToast(id) {
  const index = appState.toasts.findIndex(function (item) { return item.id === id; });
  if (index >= 0) appState.toasts.splice(index, 1);
}

export async function handleLogout() {
  const session = getSession();
  const refreshToken = session && session.refreshToken;
  if (refreshToken) {
    try {
      await logout(refreshToken);
    } catch (error) {
      /* 即使服务端撤销失败，也要清理本地登录态 */
    }
  }
  clearSession();
  appState.sheetOpen = false;
  showToast('已退出登录', 'success');
  if (route.path !== '/') navigate('/');
}

export function initStore() {
  onAuthChange(function (session) {
    appState.session = session;
  });
  window.addEventListener('hashchange', function () {
    appState.sheetOpen = false;
  });
}
