import { ref, computed, onMounted, onBeforeUnmount } from 'vue';
import { appState } from '../core/store.js';
import { initialOf, avatarTone } from '../core/utils.js';
import { listForums } from '../services/forums.js';
import { listThreads } from '../services/threads.js';

const THREAD_LIMIT = 10;

export default {
  name: 'ForumHome',
  props: { route: { type: Object, default: function () { return {}; } } },
  setup: function (props) {
    const forums = ref([]);
    const forumsLoading = ref(true);
    const forumsError = ref('');

    const threads = ref([]);
    const threadsLoading = ref(true);
    const threadsError = ref('');
    const loadingMore = ref(false);
    const hasMore = ref(false);
    let cursor = null;
    let requestSeq = 0;
    const showCreateForum = ref(false);
    const deleteTarget = ref(null);

    const session = computed(function () { return appState.session; });
    const isAdmin = computed(function () {
      return Number(session.value && session.value.user ? session.value.user.role : 0) >= 2;
    });
    const activeTab = computed(function () {
      return props.route.query && props.route.query.tab === 'forums' ? 'forums' : 'latest';
    });
    const forumNames = computed(function () {
      const map = {};
      forums.value.forEach(function (forum) { map[String(forum.id)] = forum.name; });
      return map;
    });

    /* 新帖提示条：定时看一眼最新列表，有新帖就在顶部提示 */
    const newHintCount = ref(0);
    let hintTimer = 0;
    let hintChecking = false;
    let hintLastCheck = 0;
    const showNewHint = computed(function () {
      return newHintCount.value > 0 && activeTab.value === 'latest' && !threadsLoading.value;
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
      if (activeTab.value !== 'latest') return;
      if (threadsLoading.value || loadingMore.value) return;
      const now = Date.now();
      if (now - hintLastCheck < 5000) return;
      hintChecking = true;
      hintLastCheck = now;
      try {
        const latest = await listThreads({ limit: 5 });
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

    async function loadForums() {
      forumsLoading.value = true;
      forumsError.value = '';
      try {
        forums.value = await listForums();
      } catch (error) {
        forumsError.value = (error && error.message) || '加载失败，请稍后重试';
      } finally {
        forumsLoading.value = false;
      }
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
        const items = await listThreads({ limit: limit, cursor: isReset ? null : cursor });
        if (seq !== requestSeq) return;
        if (isReset) { threads.value = items; newHintCount.value = 0; } else threads.value = threads.value.concat(items);
        hasMore.value = items.length === limit;
        if (items.length) {
          const last = items[items.length - 1];
          cursor = { createdAt: last.createdAt, id: last.id };
        }
      } catch (error) {
        if (seq !== requestSeq) return;
        if (isReset) {
          threads.value = [];
          threadsError.value = (error && error.message) || '加载失败，请稍后重试';
        }
        hasMore.value = false;
      } finally {
        if (seq === requestSeq) {
          threadsLoading.value = false;
          loadingMore.value = false;
        }
      }
    }

    function isAdminOnly(forum) {
      return Number((forum && forum.postRoleMin) || 0) >= 2;
    }

    function openCreateForum() {
      if (!isAdmin.value) return;
      showCreateForum.value = true;
    }

    function handleForumCreated() {
      showCreateForum.value = false;
      loadForums();
      window.dispatchEvent(new Event('cw:forums-changed'));
    }

    function askDeleteForum(forum) {
      if (!isAdmin.value) return;
      deleteTarget.value = forum;
    }

    function handleForumDeleted() {
      deleteTarget.value = null;
      loadForums();
      window.dispatchEvent(new Event('cw:forums-changed'));
    }

    onMounted(function () {
      loadForums();
      loadThreads(true);
      hintTimer = window.setInterval(checkNewThreads, 25000);
      document.addEventListener('visibilitychange', onVisibilityChange);
    });
    onBeforeUnmount(function () {
      window.clearInterval(hintTimer);
      document.removeEventListener('visibilitychange', onVisibilityChange);
    });

    return {
      forums: forums,
      forumsLoading: forumsLoading,
      forumsError: forumsError,
      threads: threads,
      threadsLoading: threadsLoading,
      threadsError: threadsError,
      loadingMore: loadingMore,
      hasMore: hasMore,
      session: session,
      activeTab: activeTab,
      forumNames: forumNames,
      showCreateForum: showCreateForum,
      deleteTarget: deleteTarget,
      isAdmin: isAdmin,
      loadForums: loadForums,
      loadThreads: loadThreads,
      initialOf: initialOf,
      avatarTone: avatarTone,
      isAdminOnly: isAdminOnly,
      openCreateForum: openCreateForum,
      handleForumCreated: handleForumCreated,
      askDeleteForum: askDeleteForum,
      handleForumDeleted: handleForumDeleted,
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
          <div class="feed-tabs" role="tablist" aria-label="首页分类">
            <a class="feed-tab" :class="{ active: activeTab === 'latest' }" href="#/" role="tab" :aria-selected="activeTab === 'latest' ? 'true' : 'false'">
              <UiIcon name="sparkles" :size="17" /><span>最新</span>
            </a>
            <a class="feed-tab" :class="{ active: activeTab === 'forums' }" href="#/?tab=forums" role="tab" :aria-selected="activeTab === 'forums' ? 'true' : 'false'">
              <UiIcon name="grid" :size="17" /><span>版块</span>
            </a>
          </div>

          <transition name="newhint">
            <button v-if="showNewHint" class="new-threads-hint" type="button" @click="refreshNewThreads">
              <span>{{ newHintText }}</span>
              <UiIcon name="chevronDown" :size="14" />
            </button>
          </transition>

          <template v-if="activeTab === 'latest'">
            <div v-if="!session" class="guest-banner">
              <span class="guest-banner-icon"><UiIcon name="sparkles" :size="20" /></span>
              <div class="guest-banner-text">
                <strong>欢迎来到校园墙</strong>
                <span>登录后可以发帖、点赞、收藏和评论</span>
              </div>
              <a class="btn btn-primary btn-sm guest-banner-btn" href="#/auth">登录 / 注册</a>
            </div>

            <div v-if="threadsLoading" class="post-list" aria-hidden="true">
              <div v-for="n in 4" :key="n" class="post-row skeleton-card">
                <span class="skeleton post-avatar"></span>
                <span class="post-main">
                  <span class="skeleton skeleton-line" style="width: 32%"></span>
                  <span class="skeleton skeleton-line" style="width: 82%"></span>
                  <span class="skeleton skeleton-line skeleton-line--short" style="width: 58%"></span>
                </span>
              </div>
            </div>

            <div v-else-if="threadsError" class="state-card error-state">
              <span class="state-icon"><UiIcon name="alert" :size="28" /></span>
              <h3 class="state-title">帖子加载失败</h3>
              <p class="state-text">{{ threadsError }}</p>
              <button class="btn btn-primary" type="button" @click="loadThreads(true)">重新加载</button>
            </div>

            <template v-else-if="threads.length">
              <div class="post-list">
                <ThreadCard v-for="thread in threads" :key="thread.id" :thread="thread" :forum-name="forumNames[String(thread.forumId)] || ''" />
              </div>
              <div v-if="loadingMore" class="infinite-loading" role="status" aria-live="polite">
                <span class="spinner spinner--blue" aria-hidden="true"></span>
                <span>正在加载更多…</span>
              </div>
              <InfiniteScroll :has-more="hasMore" :loading="loadingMore || threadsLoading" @intersect="loadThreads(false)" />
            </template>

            <div v-else class="state-card empty-state">
              <span class="state-icon"><UiIcon name="comment" :size="28" /></span>
              <h3 class="state-title">还没有帖子</h3>
              <p class="state-text">来发布第一条校园动态，让校园墙热闹起来吧。</p>
              <a class="btn btn-primary" href="#/new">发布帖子</a>
            </div>
          </template>

          <template v-else>
            <div v-if="forumsLoading" class="forum-list" aria-hidden="true">
              <div v-for="n in 4" :key="n" class="forum-card skeleton-card">
                <span class="skeleton forum-avatar"></span>
                <span class="forum-main">
                  <span class="skeleton skeleton-line" style="width: 34%"></span>
                  <span class="skeleton skeleton-line skeleton-line--short" style="width: 72%"></span>
                </span>
              </div>
            </div>

            <div v-else-if="forumsError" class="state-card error-state">
              <span class="state-icon"><UiIcon name="alert" :size="28" /></span>
              <h3 class="state-title">版块加载失败</h3>
              <p class="state-text">{{ forumsError }}</p>
              <button class="btn btn-primary" type="button" @click="loadForums">重新加载</button>
            </div>

            <template v-else-if="forums.length">
              <div class="forums-intro">
                <span class="forums-intro-icon"><UiIcon name="grid" :size="20" /></span>
                <div>
                  <h2>探索校园版块</h2>
                  <p>找到志同道合的同学，一起聊聊校园里的新鲜事</p>
                </div>
                <button v-if="isAdmin" class="btn btn-primary btn-sm forums-create-btn" type="button" @click="openCreateForum">
                  <UiIcon name="plus" :size="16" />
                  <span>创建板块</span>
                </button>
              </div>
              <div class="forum-list">
                <div v-for="forum in forums" :key="forum.id" class="forum-card forum-card--rich">
                  <a class="forum-card-link" :href="'#/forum/' + forum.id">
                    <span class="forum-avatar" :class="'tone-' + avatarTone(forum.name)">{{ initialOf(forum.name) }}</span>
                    <span class="forum-main">
                      <span class="forum-head">
                        <span class="forum-name">{{ forum.name }}</span>
                        <span v-if="isAdminOnly(forum)" class="admin-pill admin-pill--sm">
                          <UiIcon name="lock" :size="12" /><span>仅管理员可发帖</span>
                        </span>
                      </span>
                      <span class="forum-desc">{{ forum.description || '这个版块还没有简介，点进去看看吧。' }}</span>
                      <span class="forum-meta">
                        <span><UiIcon name="comment" :size="13" /> {{ forum.threadCount || 0 }} 个帖子</span>
                      </span>
                    </span>
                    <span class="forum-arrow" aria-hidden="true"><UiIcon name="chevronRight" :size="18" /></span>
                  </a>
                  <button v-if="isAdmin" class="forum-delete-btn" type="button" :aria-label="'删除板块 ' + forum.name" :title="'删除板块'" @click="askDeleteForum(forum)">
                    <UiIcon name="trash" :size="17" />
                  </button>
                </div>
              </div>
            </template>

            <div v-else class="state-card empty-state">
              <span class="state-icon"><UiIcon name="grid" :size="28" /></span>
              <h3 class="state-title">暂时还没有版块</h3>
              <p class="state-text">版块还在准备中，稍后再来看看吧。</p>
              <button v-if="isAdmin" class="btn btn-primary" type="button" @click="openCreateForum">
                <UiIcon name="plus" :size="16" />
                <span>创建第一个板块</span>
              </button>
            </div>
          </template>
        </main>

        <RightSidebar />
      </div>
      <CreateForumModal :open="showCreateForum" @close="showCreateForum = false" @created="handleForumCreated" />
      <DeleteForumModal :open="!!deleteTarget" :forum="deleteTarget" @close="deleteTarget = null" @deleted="handleForumDeleted" />
    </div>
  `
};
