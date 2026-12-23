import { reactive, watch } from 'vue';
import { appState, showToast } from './store.js';

export const rtState = reactive({
  connected: false,
  unreadMessages: 0,
  unreadNotifications: 0,
  lastPm: null,
  lastNotification: null
});

let socket = null;
let currentToken = '';
let reconnectTimer = null;
let retryDelay = 1000;
let manualClose = false;
const listeners = new Set();

export function onRealtime(fn) {
  listeners.add(fn);
  return function () { listeners.delete(fn); };
}

function emit(evt) {
  listeners.forEach(function (fn) {
    try { fn(evt); } catch (error) { /* ignore */ }
  });
}

function wsUrl(token) {
  const loc = window.location;
  const proto = loc.protocol === 'https:' ? 'wss:' : 'ws:';
  return proto + '//' + loc.host + '/ws?token=' + encodeURIComponent(token);
}

export function isRealtimeOpen() {
  return !!socket && socket.readyState === 1;
}

export function wsSend(payload) {
  if (!socket || socket.readyState !== 1) return false;
  try {
    socket.send(JSON.stringify(payload));
    return true;
  } catch (error) {
    return false;
  }
}

export function disconnectRealtime() {
  manualClose = true;
  currentToken = '';
  rtState.connected = false;
  window.clearTimeout(reconnectTimer);
  if (socket) {
    try { socket.close(); } catch (error) { /* ignore */ }
    socket = null;
  }
}

function scheduleReconnect() {
  window.clearTimeout(reconnectTimer);
  const delay = retryDelay;
  retryDelay = Math.min(15000, retryDelay * 2);
  reconnectTimer = window.setTimeout(function () {
    const session = appState.session;
    if (session && session.accessToken) connectRealtime();
  }, delay);
}

export function connectRealtime() {
  const session = appState.session;
  const token = session && session.accessToken ? session.accessToken : '';
  if (!token) { disconnectRealtime(); return; }
  if (socket && currentToken === token && (socket.readyState === 0 || socket.readyState === 1)) return;
  manualClose = false;
  window.clearTimeout(reconnectTimer);
  if (socket) {
    try { socket.close(); } catch (error) { /* ignore */ }
    socket = null;
  }
  currentToken = token;
  let ws;
  try {
    ws = new WebSocket(wsUrl(token));
  } catch (error) {
    scheduleReconnect();
    return;
  }
  socket = ws;
  ws.onopen = function () {
    if (socket !== ws) return;
    retryDelay = 1000;
    rtState.connected = true;
  };
  ws.onmessage = function (event) {
    if (socket !== ws) return;
    let data = null;
    try { data = JSON.parse(event.data); } catch (error) { return; }
    if (data && data.type) handleEvent(data);
  };
  ws.onclose = function () {
    if (socket !== ws) return;
    socket = null;
    rtState.connected = false;
    if (currentToken && !manualClose) scheduleReconnect();
  };
  ws.onerror = function () { /* onclose 里统一重连 */ };
}

function handleEvent(data) {
  if (data.type === 'hello') {
    rtState.unreadMessages = Number(data.unreadMessages) || 0;
    rtState.unreadNotifications = Number(data.unreadNotifications) || 0;
  } else if (data.type === 'pm') {
    const total = Number(data.unread);
    rtState.unreadMessages = Number.isFinite(total) && total >= 0 ? total : rtState.unreadMessages + 1;
    rtState.lastPm = data;
    const preview = String((data.message && data.message.content) || '').slice(0, 30);
    showToast('收到 ' + (data.fromName || '同学') + ' 的私信：' + preview, 'info');
  } else if (data.type === 'notification') {
    rtState.unreadNotifications = rtState.unreadNotifications + 1;
    rtState.lastNotification = data;
    const label = data.kind === 'like' ? '赞了你的帖子' : data.kind === 'favorite' ? '收藏了你的帖子' : '评论了你的帖子';
    showToast((data.actorName || '有人') + ' ' + label + '《' + (data.threadTitle || '') + '》', 'info');
  } else if (data.type === 'pm_error') {
    showToast(data.message || '私信发送失败', 'error');
  }
  emit(data);
}

export function initRealtime() {
  watch(function () {
    const session = appState.session;
    return session && session.accessToken ? session.accessToken : '';
  }, function () { connectRealtime(); }, { immediate: true });
}
