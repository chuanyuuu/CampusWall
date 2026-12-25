import { ref, computed, onMounted, watch } from 'vue';
import { appState, showToast } from '../core/store.js';
import { listForums } from '../services/forums.js';
import AccountSettings from '../components/AccountSettings.js';
import { listMyThreads, listMyLikes, listMyFavorites } from '../services/threads.js';

const THREAD_LIMIT = 10;

const TAB_META = {
  posts: {
    title: '我的帖子',
    sub: '你发布过的全部帖子',
    emptyTitle: '你还没有发布过帖子',
    emptyText: '把你的校园见闻分享出来，让同学们看到吧。'
  },
  likes: {
    title: '我的点赞',
    sub: '你点赞过的帖子',
    emptyTitle: '还没有点赞过帖子',
    emptyText: '看到喜欢的帖子，点个赞支持一下作者吧。'
  },
  favorites: {
    title: '我的收藏',
    sub: '你收藏过的帖子',
    emptyTitle: '还没有收藏过帖子',
    emptyText: '把想反复阅读的帖子收藏起来吧。'
  }
};

export default {
  name: 'MyActivity',
  components: { AccountSettings: AccountSettings },
  props: { route: { type: Object, default: function () { return {}; } } },
  setup: function (props) {
    const tab = computed(function () {
      const value = props.route.query && props.route.query.tab;
      return value === 'likes' || value === 'favorites' || value === 'settings' ? value : 'posts';
    });
    const meta = computed(function () { return TAB_META[tab.value] || TAB_META.posts; });
    const pageTitle = computed(function () { return tab.value === 'settings' ? '账号设置' : '我的校园墙'; });
    const pageSub = computed(function () {
      if (tab.value === 'settings') return '修改你的头像、用户名、个人简介和登录密码';
      return '管理你发布的帖子，以及点赞、收藏过的内容';
    });
    const session = computed(function () { return appState.session; });
    const loginHref = computed(function () {
      return '#/auth?redirect=' + encodeURIComponent('/me?tab=' + tab.value);
    });

    const forums = ref([]);
    const threads = ref([]);
    const loading = ref(true);
    const error = ref('');
    const loadingMore = ref(false);
    const hasMore = ref(false);
    let cursor = null;
    let requestSeq = 0;

    const forumNames = computed(function () {
      const map = {};
      forums.value.forEach(function (forum) { map[String(forum.id)] = forum.name; });
      return map;
    });

    function fetchPage(options) {
      if (tab.value === 'likes') return listMyLikes(options);
      if (tab.value === 'favorites') return listMyFavorites(options);
      return listMyThreads(options);
    }

    async function load(reset) {
      if (!session.value || tab.value === 'settings') {
        threads.value = [];
        loading.value = false;
        loadingMore.value = false;
        return;
      }
      const isReset = reset !== false;
      if (!isReset && (loadingMore.value || !hasMore.value)) return;
      if (isReset) {
        loading.value = true;
        error.value = '';
        cursor = null;
        hasMore.value = false;
        loadingMore.value = false;
      } else {
        loadingMore.value = true;
      }

      const seq = ++requestSeq;
      const limit = THREAD_LIMIT;
      try {
        const items = await fetchPage({ limit: limit, cursor: isReset ? null : cursor });
        if (seq !== requestSeq) return;
        if (isReset) threads.value = items; else threads.value = threads.value.concat(items);
        hasMore.value = items.length === limit;
        if (items.length) {
          const last = items[items.length - 1];
          cursor = { createdAt: last.createdAt, id: last.id };
        }
      } catch (requestError) {
        if (seq !== requestSeq) return;
        if (isReset) {
          threads.value = [];
          error.value = (requestError && requestError.message) || '加载失败，请稍后重试';
        } else {
          showToast((requestError && requestError.message) || '加载更多失败', 'error');
        }
        hasMore.value = false;
      } finally {
        if (seq === requestSeq) {
          loading.value = false;
          loadingMore.value = false;
        }
      }
    }

    onMounted(function () {
      listForums().then(function (list) { forums.value = list; }).catch(function () {});
      if (session.value && tab.value !== 'settings') {
        load(true);
      } else {
        loading.value = false;
      }
    });

    watch(tab, function () {
      if (tab.value === 'settings') {
        requestSeq += 1;
        loading.value = false;
        loadingMore.value = false;
        return;
      }
      if (session.value) {
        load(true);
      } else {
        threads.value = [];
        error.value = '';
        loading.value = false;
      }
    });

    return {
      tab: tab,
      meta: meta,
      pageTitle: pageTitle,
      pageSub: pageSub,
      session: session,
      loginHref: loginHref,
      threads: threads,
      loading: loading,
      error: error,
      loadingMore: loadingMore,
      hasMore: hasMore,
      forumNames: forumNames,
      load: load
    };
  },
  template: `
    <div class="page-shell">
      <div class="layout">
        <SideBar />
        <main class="center-column">
        <div class="detail-topbar">
          <a class="ghost-btn" href="#/"><UiIcon name="back" :size="18" /><span>返回论坛</span></a>
          <span class="muted-label">我的校园墙</span>
        </div>

        <div v-if="!session" class="state-card empty-state">
          <span class="state-icon"><UiIcon name="user" :size="28" /></span>
          <h2 class="state-title">登录后查看我的校园墙</h2>
          <p class="state-text">登录后可以查看自己发布的帖子，以及点赞和收藏过的内容。</p>
          <a class="btn btn-primary" :href="loginHref">去登录</a>
        </div>

        <template v-else>
          <section class="page-heading">
            <h1 class="page-heading-title">{{ pageTitle }}</h1>
            <p class="page-heading-sub">{{ pageSub }}</p>
          </section>

          <nav class="tab-nav" aria-label="我的帖子分类">
            <a class="tab-link" :class="{ active: tab === 'posts' }" href="#/me?tab=posts">我的帖子</a>
            <a class="tab-link" :class="{ active: tab === 'likes' }" href="#/me?tab=likes">我的点赞</a>
            <a class="tab-link" :class="{ active: tab === 'favorites' }" href="#/me?tab=favorites">我的收藏</a>
            <a class="tab-link" :class="{ active: tab === 'settings' }" href="#/me?tab=settings">账号设置</a>
          </nav>

          <section v-if="tab !== 'settings'" class="section">
            <div class="section-head">
              <div>
                <h2 class="section-title">{{ meta.title }}</h2>
                <p class="section-sub">{{ meta.sub }}</p>
              </div>
              <button class="icon-btn" :class="{ spinning: loading }" type="button" aria-label="刷新" title="刷新" :disabled="loading" @click="load(true)">
                <UiIcon name="refresh" :size="19" />
              </button>
            </div>

            <div v-if="loading" class="post-list" aria-hidden="true">
              <div v-for="n in 3" :key="n" class="post-row skeleton-card">
                <span class="skeleton post-avatar"></span>
                <span class="post-main">
                  <span class="skeleton skeleton-line" style="width: 32%"></span>
                  <span class="skeleton skeleton-line" style="width: 74%"></span>
                  <span class="skeleton skeleton-line skeleton-line--short" style="width: 44%"></span>
                </span>
              </div>
            </div>

            <div v-else-if="error" class="state-card error-state">
              <span class="state-icon"><UiIcon name="alert" :size="28" /></span>
              <h3 class="state-title">加载失败</h3>
              <p class="state-text">{{ error }}</p>
              <button class="btn btn-primary" type="button" @click="load(true)">重新加载</button>
            </div>

            <template v-else-if="threads.length">
              <div class="post-list">
                <ThreadCard v-for="thread in threads" :key="thread.id" :thread="thread" :forum-name="forumNames[String(thread.forumId)] || ''" />
              </div>
              <div v-if="loadingMore" class="infinite-loading" role="status" aria-live="polite">
                <span class="spinner spinner--blue" aria-hidden="true"></span>
                <span>正在加载更多…</span>
              </div>
              <InfiniteScroll :has-more="hasMore" :loading="loadingMore || loading" @intersect="load(false)" />
            </template>

            <div v-else class="state-card empty-state">
              <span class="state-icon"><UiIcon :name="tab === 'posts' ? 'edit' : (tab === 'likes' ? 'heart' : 'bookmark')" :size="28" /></span>
              <h3 class="state-title">{{ meta.emptyTitle }}</h3>
              <p class="state-text">{{ meta.emptyText }}</p>
              <a v-if="tab === 'posts'" class="btn btn-primary" href="#/new">去发帖</a>
              <a v-else class="btn btn-primary" href="#/">去逛逛</a>
            </div>
          </section>
          <AccountSettings v-else />
        </template>
        </main>
        <RightSidebar />
      </div>
    </div>
  `
};
