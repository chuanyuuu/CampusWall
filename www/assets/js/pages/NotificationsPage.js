import { ref, computed, onMounted } from 'vue';
import { appState } from '../core/store.js';
import { rtState } from '../core/ws.js';
import { listNotifications, markNotificationsRead } from '../services/messages.js';
import { timeAgo } from '../core/utils.js';

export default {
  name: 'NotificationsPage',
  setup: function () {
    const loggedIn = computed(function () { return !!(appState.session && appState.session.accessToken); });
    const items = ref([]);
    const loading = ref(false);
    const error = ref('');

    function kindText(n) {
      if (n.kind === 'like') return '赞了你的帖子';
      if (n.kind === 'favorite') return '收藏了你的帖子';
      if (n.kind === 'comment') return '评论了你的帖子';
      return '和你互动了';
    }
    function kindIcon(n) {
      return n.kind === 'like' ? 'heart' : n.kind === 'favorite' ? 'bookmark' : 'comment';
    }

    async function load() {
      if (!loggedIn.value) return;
      loading.value = true;
      error.value = '';
      try {
        const data = await listNotifications(50);
        items.value = (data && data.notifications) || [];
        const unread = (data && data.unread) || 0;
        if (unread > 0) {
          try { await markNotificationsRead(); } catch (e) { /* ignore */ }
          rtState.unreadNotifications = 0;
        }
      } catch (err) {
        error.value = (err && err.message) || '加载消息提醒失败';
      } finally {
        loading.value = false;
      }
    }

    onMounted(load);

    return {
      loggedIn: loggedIn,
      items: items,
      loading: loading,
      error: error,
      kindText: kindText,
      kindIcon: kindIcon,
      timeAgo: timeAgo,
      load: load
    };
  },
  template: `
    <div class="page-shell notifications-page">
      <div class="layout">
        <SideBar />
        <main class="center-column">
          <div class="detail-topbar">
            <a class="ghost-btn" href="#/"><UiIcon name="back" :size="18" /><span>返回论坛</span></a>
            <span class="muted-label">消息提醒</span>
          </div>

          <div v-if="!loggedIn" class="state-card empty-state">
            <span class="state-icon"><UiIcon name="bell" :size="28" /></span>
            <h3 class="state-title">登录后查看消息提醒</h3>
            <p class="state-text">别人点赞、收藏、评论你的帖子时会在这里提醒你。</p>
            <a class="btn btn-primary" href="#/auth?redirect=%2Fnotifications">去登录</a>
          </div>
          <div v-else-if="loading" class="state-card">
            <span class="state-icon"><UiIcon name="clock" :size="28" /></span>
            <p class="state-title">正在加载消息提醒…</p>
          </div>
          <div v-else-if="error" class="state-card error-state">
            <span class="state-icon"><UiIcon name="alert" :size="28" /></span>
            <h3 class="state-title">加载失败</h3>
            <p class="state-text">{{ error }}</p>
            <button class="btn btn-primary" type="button" @click="load">重试</button>
          </div>
          <div v-else-if="!items.length" class="state-card empty-state">
            <span class="state-icon"><UiIcon name="bell" :size="28" /></span>
            <h3 class="state-title">暂时没有消息提醒</h3>
            <p class="state-text">有人点赞、收藏、评论你的帖子时会在这里出现。</p>
          </div>
          <div v-else class="notice-list">
            <a v-for="n in items" :key="n.id" class="notice-row" :class="{ 'is-unread': !n.isRead }" :href="'#/thread/' + n.threadId">
              <span class="notice-icon" :class="'notice-icon--' + n.kind"><UiIcon :name="kindIcon(n)" :size="18" /></span>
              <span class="notice-main">
                <span class="notice-text"><strong>{{ n.actorName }}</strong> {{ kindText(n) }}<span class="notice-title">《{{ n.threadTitle }}》</span></span>
                <span v-if="n.kind === 'comment' && n.content" class="notice-content">{{ n.content }}</span>
                <span class="notice-time">{{ timeAgo(n.createdAt) }}</span>
              </span>
            </a>
          </div>
        </main>
        <RightSidebar />
      </div>
    </div>
  `
};
