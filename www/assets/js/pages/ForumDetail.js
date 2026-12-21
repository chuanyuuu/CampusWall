import { ref, computed, onMounted, onBeforeUnmount } from 'vue';
import { appState } from '../core/store.js';
import { initialOf, avatarTone } from '../core/utils.js';
import { listForums } from '../services/forums.js';
import { listThreads } from '../services/threads.js';

const THREAD_LIMIT = 10;

export default {
  name: 'ForumDetail',
  props: { route: { type: Object, default: function () { return {}; } } },
  setup: function (props) {
    const forumId = computed(function () {
      const match = /^\/forum\/([^/]+)$/.exec(props.route.path || '');
      return match ? decodeURIComponent(match[1]) : '';
    });

    const forum = ref(null);
    const loading = ref(true);
    const error = ref('');
    const session = computed(function () { return appState.session; });
    const userRole = computed(function () {
      return Number(session.value && session.value.user ? session.value.user.role : 0);
    });
    const adminOnly = computed(function () {
      return !!forum.value && Number(forum.value.postRoleMin || 0) >= 2;
    });
    const canPost = computed(function () {
      return !!forum.value && !!session.value &&
        Number(userRole.value) >= Number(forum.value.postRoleMin || 0);
    });
    const loginHref = computed(function () {
      const target = '/new?forumId=' + (forum.value ? forum.value.id : '');
      return '#/auth?redirect=' + encodeURIComponent(target);
    });
    const threads = ref([]);
    const threadsLoading = ref(true);
    const threadsError = ref('');
    const loadingMore = ref(false);
    const hasMore = ref(false);
    let cursor = null;
    let requestSeq = 0;

    /* 新帖提示条：定时看一眼本版块最新列表，有新帖就在顶部提示 */
    const newHintCount = ref(0);
    let hintTimer = 0;
    let hintChecking = false;
    let hintLastCheck = 0;
    const showNewHint = computed(function () {
      return newHintCount.value > 0 && !threadsLoading.value;
    });
    const newHintText = computed(function () {
      const n = newHintCount.value;
      return (n >= 5 ? '有多条新帖' : '有 ' + n + ' 条新帖') + '，点击刷新';
    });
    function isNewerThread(item, base) {
      const aTime = Number(item.createdAt) || 0;
      const bTime = Number(base.createdAt) || 0;
      if (aTime !== bTime) return aTime > bTime;
      return (Number(item.id) || 0) > (Number(base.id) || 0);
    }
    async function checkNewThreads() {
      if (hintChecking || document.hidden) return;
      if (threadsLoading.value || loadingMore.value) return;
      const now = Date.now();
      if (now - hintLastCheck < 5000) return;
      hintChecking = true;
      hintLastCheck = now;
      try {
        const latest = await listThreads({ forumId: forumId.value, limit: 5 });
        const top = threads.value.length ? threads.value[0] : null;
        const known = new Set(threads.value.map(function (item) { return Number(item.id); }));
        const fresh = latest.filter(function (item) {
          if (known.has(Number(item.id))) return false;
          return !top || isNewerThread(item, top);
        });
        newHintCount.value = fresh.length;
      } catch (error) {
        /* 网络抖动时静默忽略 */
      } finally {
        hintChecking = false;
      }
    }
    function onVisibilityChange() {
      if (!document.hidden) checkNewThreads();
    }
    function refreshNewThreads() {
      newHintCount.value = 0;
      loadThreads(true);
      window.scrollTo({ top: 0, behavior: 'smooth' });
    }

    async function loadForum() {
      const list = await listForums();
      const found = list.find(function (item) { return String(item.id) === String(forumId.value); });
      forum.value = found ? {
        id: found.id,
        name: found.name || '未命名版块',
        description: found.description || '',
        postRoleMin: Number(found.postRoleMin || 0),
        threadCount: Number(found.threadCount || 0),
        postCount: Number(found.postCount || 0)
      } : null;
    }

    async function loadThreads(reset) {
      const isReset = reset !== false;
      if (!isReset && (loadingMore.value || !hasMore.value)) return;
      if (isReset) {
        threadsLoading.value = true;
        threadsError.value = '';
        cursor = null;
        hasMore.value = false;
        loadingMore.value = false;
      } else {
        loadingMore.value = true;
      }

      const seq = ++requestSeq;
      const limit = THREAD_LIMIT;
      try {
        const items = await listThreads({
          forumId: forumId.value,
          limit: limit,
          cursor: isReset ? null : cursor
        });
        if (seq !== requestSeq) return;
        if (isReset) { threads.value = items; newHintCount.value = 0; } else threads.value = threads.value.concat(items);
        hasMore.value = items.length === limit;
        if (items.length) {
          const last = items[items.length - 1];
          cursor = { createdAt: last.createdAt, id: last.id };
        }
      } catch (requestError) {
        if (seq !== requestSeq) return;
        if (isReset) {
          threads.value = [];
          threadsError.value = (requestError && requestError.message) || '加载失败，请稍后重试';
        } else {
          threadsError.value = '';
        }
        hasMore.value = false;
      } finally {
        if (seq === requestSeq) {
          threadsLoading.value = false;
          loadingMore.value = false;
        }
      }
    }

    async function load() {
      loading.value = true;
      error.value = '';
      forum.value = null;
      try {
        await loadForum();
      } catch (requestError) {
        error.value = (requestError && requestError.message) || '加载失败，请稍后重试';
      } finally {
        loading.value = false;
      }
      if (!error.value && forum.value) {
        loadThreads(true);
      } else {
        threadsLoading.value = false;
      }
    }

    onMounted(function () {
      load();
      hintTimer = window.setInterval(checkNewThreads, 25000);
      document.addEventListener('visibilitychange', onVisibilityChange);
    });
    onBeforeUnmount(function () {
      window.clearInterval(hintTimer);
      document.removeEventListener('visibilitychange', onVisibilityChange);
    });

    return {
      forum: forum,
      loading: loading,
      error: error,
      threads: threads,
      threadsLoading: threadsLoading,
      threadsError: threadsError,
      loadingMore: loadingMore,
      hasMore: hasMore,
      session: session,
      adminOnly: adminOnly,
      canPost: canPost,
      loginHref: loginHref,
      load: load,
      loadThreads: loadThreads,
      initialOf: initialOf,
      avatarTone: avatarTone,
      showNewHint: showNewHint,
      newHintText: newHintText,
      refreshNewThreads: refreshNewThreads
    };
  },
  template: `
    <div class="page-shell">
      <div class="layout">
        <SideBar />
        <main class="center-column">
        <div class="detail-topbar">
          <a class="ghost-btn" href="#/"><UiIcon name="back" :size="18" /><span>返回论坛</span></a>
          <div class="detail-actions">
            <a v-if="canPost" class="btn btn-primary btn-sm" :href="'#/new?forumId=' + forum.id">
              <UiIcon name="plus" :size="17" /><span>发帖</span>
            </a>
            <span v-else-if="forum && adminOnly" class="admin-pill admin-pill--sm">
              <UiIcon name="lock" :size="13" /><span>仅管理员可发帖</span>
            </span>
            <button class="ghost-btn" :class="{ spinning: loading || threadsLoading }" type="button" :disabled="loading || threadsLoading" @click="load">
              <UiIcon name="refresh" :size="18" /><span>刷新</span>
            </button>
          </div>
        </div>

        <transition name="newhint">
          <button v-if="showNewHint" class="new-threads-hint" type="button" @click="refreshNewThreads">
            <span>{{ newHintText }}</span>
            <UiIcon name="chevronDown" :size="14" />
          </button>
        </transition>

        <div v-if="loading" class="state-card">
          <span class="state-icon"><UiIcon name="clock" :size="28" /></span>
          <p class="state-title">正在加载版块…</p>
        </div>

        <div v-else-if="error" class="state-card error-state">
          <span class="state-icon"><UiIcon name="alert" :size="28" /></span>
          <h3 class="state-title">加载失败</h3>
          <p class="state-text">{{ error }}</p>
          <button class="btn btn-primary" type="button" @click="load">重新加载</button>
        </div>

        <div v-else-if="!forum" class="state-card empty-state">
          <span class="state-icon"><UiIcon name="alert" :size="28" /></span>
          <h2 class="state-title">版块不存在</h2>
          <p class="state-text">这个版块可能已经被删除或暂时不可用。</p>
          <a class="btn btn-primary" href="#/">回到论坛</a>
        </div>

        <template v-else>
          <section class="forum-hero">
            <div class="forum-banner" aria-hidden="true"><span class="forum-banner-glow"></span></div>
            <div class="forum-hero-body">
              <span class="forum-hero-avatar" :class="'tone-' + avatarTone(forum.name)">{{ initialOf(forum.name) }}</span>
              <div class="forum-hero-main">
                <div class="forum-title-row">
                  <h1 class="forum-hero-title">{{ forum.name }}</h1>
                  <span v-if="adminOnly" class="admin-pill">
                    <UiIcon name="lock" :size="13" /><span>仅管理员可发帖</span>
                  </span>
                </div>
                <p class="forum-hero-desc">{{ forum.description || '这个版块还没有简介。' }}</p>
                <div class="forum-hero-stats">
                  <span><strong>{{ forum.threadCount || 0 }}</strong> 个帖子</span>
                  <span class="dot">·</span>
                  <span>欢迎分享你的想法</span>
                </div>
              </div>
            </div>
          </section>

          <section class="section">
            <div class="section-head">
              <div>
                <h2 class="section-title">最新帖子</h2>
                <p class="section-sub">看看这个版块里大家都在聊什么</p>
              </div>
            </div>

            <div v-if="threadsLoading" class="post-list" aria-hidden="true">
              <div v-for="n in 3" :key="n" class="post-row skeleton-card">
                <span class="skeleton post-avatar"></span>
                <span class="post-main">
                  <span class="skeleton skeleton-line" style="width: 30%"></span>
                  <span class="skeleton skeleton-line" style="width: 76%"></span>
                  <span class="skeleton skeleton-line skeleton-line--short" style="width: 42%"></span>
                </span>
              </div>
            </div>

            <div v-else-if="threadsError" class="state-card error-state">
              <span class="state-icon"><UiIcon name="alert" :size="28" /></span>
              <h3 class="state-title">帖子加载失败</h3>
              <p class="state-text">{{ threadsError }}</p>
              <button class="btn btn-primary" type="button" @click="loadThreads(true)">重新加载</button>
            </div>

            <div v-else-if="threads.length" class="post-list">
              <ThreadCard v-for="thread in threads" :key="thread.id" :thread="thread" :forum-name="forum.name" />
              <div v-if="loadingMore" class="infinite-loading" role="status" aria-live="polite">
                <span class="spinner spinner--blue" aria-hidden="true"></span>
                <span>正在加载更多…</span>
              </div>
              <InfiniteScroll :has-more="hasMore" :loading="loadingMore || threadsLoading" @intersect="loadThreads(false)" />
            </div>

            <div v-else class="state-card empty-state">
              <span class="state-icon"><UiIcon name="comment" :size="28" /></span>
              <h3 class="state-title">这个版块还没有帖子</h3>
              <p class="state-text">{{ adminOnly ? '公告区仅管理员可发帖，暂时等待管理员发布公告。' : '来成为第一个发帖的人吧。' }}</p>
              <a v-if="canPost" class="btn btn-primary" :href="'#/new?forumId=' + forum.id">发布第一帖</a>
              <a v-else-if="!session" class="btn btn-primary" :href="loginHref">登录后发帖</a>
            </div>
          </section>
        </template>
        </main>
        <RightSidebar />
      </div>
    </div>
  `
};
