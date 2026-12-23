import { ref, computed, watch, onMounted, onBeforeUnmount } from 'vue';
import { route, navigate } from '../core/router.js';
import { listForums } from '../services/forums.js';
import { searchThreads } from '../services/threads.js';
import { searchUsers } from '../services/user.js';
import { initialOf, avatarTone } from '../core/utils.js';

const LIMIT = 10;

export default {
  name: 'SearchPage',
  props: { route: { type: Object, default: function () { return {}; } } },
  setup: function (props) {
    const keyword = ref((props.route.query && props.route.query.q) || '');
    const threads = ref([]);
    const loading = ref(false);
    const loadingMore = ref(false);
    const hasMore = ref(false);
    const error = ref('');
    const searched = ref(false);
    const forums = ref([]);
    const suggestions = ['校园', '社团', '食堂', '考试'];
    const searchType = ref((props.route.query && props.route.query.type) === 'users' ? 'users' : 'threads');
    const users = ref([]);
    const usersLoading = ref(false);
    const usersSearched = ref(false);
    const usersError = ref('');
    let usersSeq = 0;
    let cursor = null;
    let requestSeq = 0;
    let searchTimer = null;

    const forumNames = computed(function () {
      const map = {};
      forums.value.forEach(function (forum) { map[String(forum.id)] = forum.name; });
      return map;
    });

    async function runSearch(reset) {
      const isReset = reset !== false;
      const text = keyword.value.trim();
      if (!text) {
        threads.value = [];
        loading.value = false;
        loadingMore.value = false;
        searched.value = false;
        error.value = '';
        hasMore.value = false;
        return;
      }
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
      try {
        const items = await searchThreads(text, { limit: LIMIT, cursor: isReset ? null : cursor });
        if (seq !== requestSeq) return;
        if (isReset) threads.value = items; else threads.value = threads.value.concat(items);
        hasMore.value = items.length === LIMIT;
        searched.value = true;
        if (items.length) {
          const last = items[items.length - 1];
          cursor = { createdAt: last.createdAt, id: last.id };
        }
      } catch (requestError) {
        if (seq !== requestSeq) return;
        if (isReset) {
          threads.value = [];
          error.value = (requestError && requestError.message) || '搜索失败，请稍后重试';
          searched.value = true;
        }
        hasMore.value = false;
      } finally {
        if (seq === requestSeq) {
          loading.value = false;
          loadingMore.value = false;
        }
      }
    }

    async function runUserSearch() {
      const text = keyword.value.trim();
      const seq = ++usersSeq;
      usersError.value = '';
      if (!text) {
        users.value = [];
        usersLoading.value = false;
        usersSearched.value = false;
        return;
      }
      usersLoading.value = true;
      try {
        const list = await searchUsers(text);
        if (seq !== usersSeq) return;
        users.value = list || [];
        usersSearched.value = true;
      } catch (err) {
        if (seq !== usersSeq) return;
        users.value = [];
        usersError.value = (err && err.message) || '搜索失败，请稍后重试';
        usersSearched.value = true;
      } finally {
        if (seq === usersSeq) usersLoading.value = false;
      }
    }

    function scheduleSearch() {
      window.clearTimeout(searchTimer);
      searchTimer = window.setTimeout(function () {
        if (searchType.value === 'users') runUserSearch();
        else runSearch(true);
      }, 320);
    }

    function setType(type) {
      const next = type === 'users' ? 'users' : 'threads';
      if (searchType.value === next) return;
      searchType.value = next;
      const query = {};
      const text = keyword.value.trim();
      if (text) query.q = text;
      if (next === 'users') query.type = 'users';
      navigate('/search', query);
      if (next === 'users') runUserSearch(); else runSearch(true);
    }

    watch(function () { return props.route.query && props.route.query.type; }, function (t) {
      const next = t === 'users' ? 'users' : 'threads';
      if (next !== searchType.value) {
        searchType.value = next;
        if (next === 'users') runUserSearch(); else runSearch(true);
      }
    });

    watch(keyword, function () { scheduleSearch(); });

    watch(function () { return props.route.query && props.route.query.q; }, function (q) {
      const target = q || '';
      if (target !== keyword.value) keyword.value = target;
    });

    function submit() {
      const text = keyword.value.trim();
      if (!text) return;
      const query = { q: text };
      if (searchType.value === 'users') query.type = 'users';
      navigate('/search', query);
      if (searchType.value === 'users') runUserSearch(); else runSearch(true);
    }

    function useSuggestion(tag) {
      keyword.value = tag;
    }

    onMounted(function () {
      listForums().then(function (list) { forums.value = list; }).catch(function () {});
      if (keyword.value.trim()) {
        if (searchType.value === 'users') runUserSearch(); else runSearch(true);
      }
    });
    onBeforeUnmount(function () { window.clearTimeout(searchTimer); });

    return {
      keyword: keyword,
      threads: threads,
      loading: loading,
      loadingMore: loadingMore,
      hasMore: hasMore,
      error: error,
      searched: searched,
      forumNames: forumNames,
      suggestions: suggestions,
      submit: submit,
      useSuggestion: useSuggestion,
      runSearch: runSearch,
      searchType: searchType,
      users: users,
      usersLoading: usersLoading,
      usersSearched: usersSearched,
      usersError: usersError,
      runUserSearch: runUserSearch,
      setType: setType,
      initialOf: initialOf,
      avatarTone: avatarTone
    };
  },
  template: `
    <div class="page-shell">
      <div class="layout">
        <SideBar />
        <main class="center-column">
          <div class="search-header">
            <a class="icon-btn" href="#/" aria-label="返回首页"><UiIcon name="back" :size="20" /></a>
            <SearchBox v-model="keyword" :placeholder="searchType === 'users' ? '搜索用户名' : '搜索帖子'" @submit="submit" />
          </div>

          <div class="search-tabs" role="tablist" aria-label="搜索类型">
            <button class="search-tab" :class="{ active: searchType === 'threads' }" type="button" role="tab" :aria-selected="searchType === 'threads' ? 'true' : 'false'" @click="setType('threads')">帖子</button>
            <button class="search-tab" :class="{ active: searchType === 'users' }" type="button" role="tab" :aria-selected="searchType === 'users' ? 'true' : 'false'" @click="setType('users')">用户</button>
          </div>

          <div v-if="!keyword.trim()" class="state-card empty-state search-empty">
            <span class="state-icon"><UiIcon name="search" :size="28" /></span>
            <h3 class="state-title">搜索校园墙</h3>
            <p class="state-text">输入关键词，寻找你感兴趣的帖子和讨论。</p>
            <div class="search-suggestions">
              <button v-for="tag in suggestions" :key="tag" class="search-chip" type="button" @click="useSuggestion(tag)"># {{ tag }}</button>
            </div>
          </div>

          <div v-else-if="searchType === 'threads' ? (loading || !searched) : (usersLoading || !usersSearched)" class="post-list" aria-hidden="true">
            <div v-for="n in 3" :key="n" class="post-row skeleton-card">
              <span class="skeleton post-avatar"></span>
              <span class="post-main">
                <span class="skeleton skeleton-line" style="width: 32%"></span>
                <span class="skeleton skeleton-line" style="width: 82%"></span>
                <span class="skeleton skeleton-line skeleton-line--short" style="width: 56%"></span>
              </span>
            </div>
          </div>

          <div v-else-if="searchType === 'threads' ? error : usersError" class="state-card error-state">
            <span class="state-icon"><UiIcon name="alert" :size="28" /></span>
            <h3 class="state-title">搜索失败</h3>
            <p class="state-text">{{ searchType === 'threads' ? error : usersError }}</p>
            <button class="btn btn-primary" type="button" @click="searchType === 'threads' ? runSearch(true) : runUserSearch()">重试</button>
          </div>

          <template v-else-if="searchType === 'threads' && threads.length">
            <div class="post-list">
              <ThreadCard v-for="thread in threads" :key="thread.id" :thread="thread" :forum-name="forumNames[String(thread.forumId)] || ''" />
            </div>
            <div v-if="loadingMore" class="infinite-loading" role="status" aria-live="polite">
              <span class="spinner spinner--blue" aria-hidden="true"></span>
              <span>正在加载更多…</span>
            </div>
            <InfiniteScroll :has-more="hasMore" :loading="loadingMore || loading" @intersect="runSearch(false)" />
          </template>

          <div v-else-if="searchType === 'users' && users.length" class="user-list">
            <a v-for="u in users" :key="u.id" class="user-row" :href="'#/user/' + u.id">
              <span class="avatar" :class="'tone-' + avatarTone(u.username)">{{ initialOf(u.username) }}</span>
              <span class="user-row-main">
                <strong>{{ u.username }}</strong>
                <span class="user-row-sub">查看主页</span>
              </span>
              <UiIcon name="chevronRight" :size="18" />
            </a>
          </div>

          <div v-else class="state-card empty-state">
            <span class="state-icon"><UiIcon name="search" :size="28" /></span>
            <h3 class="state-title">{{ searchType === 'users' ? '没有找到相关用户' : '没有找到相关帖子' }}</h3>
            <p class="state-text">{{ searchType === 'users' ? '换个用户名关键词试试吧。' : '换一个关键词试试吧。' }}</p>
          </div>
        </main>
        <RightSidebar />
      </div>
    </div>
  `
};
