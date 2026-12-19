import { ref, computed, watch, onMounted, onBeforeUnmount } from 'vue';
import { route, navigate } from '../core/router.js';
import { listForums } from '../services/forums.js';
import { searchThreads } from '../services/threads.js';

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

    function scheduleSearch() {
      window.clearTimeout(searchTimer);
      searchTimer = window.setTimeout(function () { runSearch(true); }, 320);
    }

    watch(keyword, function () { scheduleSearch(); });

    watch(function () { return props.route.query && props.route.query.q; }, function (q) {
      const target = q || '';
      if (target !== keyword.value) keyword.value = target;
    });

    function submit() {
      const text = keyword.value.trim();
      if (!text) return;
      const current = (props.route.query && props.route.query.q) || '';
      if (current === text) {
        runSearch(true);
      } else {
        navigate('/search', { q: text });
      }
    }

    function useSuggestion(tag) {
      keyword.value = tag;
    }

    onMounted(function () {
      listForums().then(function (list) { forums.value = list; }).catch(function () {});
      if (keyword.value.trim()) runSearch(true);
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
      runSearch: runSearch
    };
  },
  template: `
    <div class="page-shell">
      <div class="layout">
        <SideBar />
        <main class="center-column">
          <div class="search-header">
            <a class="icon-btn" href="#/" aria-label="返回首页"><UiIcon name="back" :size="20" /></a>
            <SearchBox v-model="keyword" placeholder="搜索帖子" @submit="submit" />
          </div>

          <div v-if="!keyword.trim()" class="state-card empty-state search-empty">
            <span class="state-icon"><UiIcon name="search" :size="28" /></span>
            <h3 class="state-title">搜索校园墙</h3>
            <p class="state-text">输入关键词，寻找你感兴趣的帖子和讨论。</p>
            <div class="search-suggestions">
              <button v-for="tag in suggestions" :key="tag" class="search-chip" type="button" @click="useSuggestion(tag)"># {{ tag }}</button>
            </div>
          </div>

          <div v-else-if="loading || !searched" class="post-list" aria-hidden="true">
            <div v-for="n in 3" :key="n" class="post-row skeleton-card">
              <span class="skeleton post-avatar"></span>
              <span class="post-main">
                <span class="skeleton skeleton-line" style="width: 32%"></span>
                <span class="skeleton skeleton-line" style="width: 82%"></span>
                <span class="skeleton skeleton-line skeleton-line--short" style="width: 56%"></span>
              </span>
            </div>
          </div>

          <div v-else-if="error" class="state-card error-state">
            <span class="state-icon"><UiIcon name="alert" :size="28" /></span>
            <h3 class="state-title">搜索失败</h3>
            <p class="state-text">{{ error }}</p>
            <button class="btn btn-primary" type="button" @click="runSearch(true)">重试</button>
          </div>

          <template v-else-if="threads.length">
            <div class="post-list">
              <ThreadCard v-for="thread in threads" :key="thread.id" :thread="thread" :forum-name="forumNames[String(thread.forumId)] || ''" />
            </div>
            <div v-if="loadingMore" class="infinite-loading" role="status" aria-live="polite">
              <span class="spinner spinner--blue" aria-hidden="true"></span>
              <span>正在加载更多…</span>
            </div>
            <InfiniteScroll :has-more="hasMore" :loading="loadingMore || loading" @intersect="runSearch(false)" />
          </template>

          <div v-else class="state-card empty-state">
            <span class="state-icon"><UiIcon name="search" :size="28" /></span>
            <h3 class="state-title">没有找到相关帖子</h3>
            <p class="state-text">换一个关键词试试吧。</p>
          </div>
        </main>
        <RightSidebar />
      </div>
    </div>
  `
};
