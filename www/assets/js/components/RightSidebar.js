import { ref, onMounted, onBeforeUnmount } from 'vue';
import { navigate } from '../core/router.js';
import { initialOf, avatarTone } from '../core/utils.js';
import { listForums } from '../services/forums.js';

export default {
  name: 'RightSidebar',
  setup: function () {
    const keyword = ref('');
    const forums = ref([]);

    function submitSearch() {
      const q = keyword.value.trim();
      navigate('/search', q ? { q: q } : undefined);
    }

    function loadForums() {
      listForums().then(function (list) {
        forums.value = list.slice(0, 5);
      }).catch(function () {});
    }

    function onForumsChanged() {
      loadForums();
    }

    onMounted(function () {
      loadForums();
      window.addEventListener('cw:forums-changed', onForumsChanged);
    });

    onBeforeUnmount(function () {
      window.removeEventListener('cw:forums-changed', onForumsChanged);
    });

    return {
      keyword: keyword,
      forums: forums,
      submitSearch: submitSearch,
      initialOf: initialOf,
      avatarTone: avatarTone
    };
  },
  template: `
    <aside class="sidebar right-sidebar">
      <div class="x-search-wrap">
        <SearchBox v-model="keyword" placeholder="搜索帖子" @submit="submitSearch" />
      </div>

      <section class="x-card x-card--trends">
        <h3 class="x-card-title">
          <span class="x-card-icon"><UiIcon name="sparkles" :size="16" /></span>
          <span>热门版块</span>
        </h3>
        <ul v-if="forums.length" class="x-trend-list">
          <li v-for="(forum, index) in forums" :key="forum.id">
            <a class="x-trend-row" :href="'#/forum/' + forum.id">
              <span class="x-trend-rank">{{ String(index + 1).padStart(2, '0') }}</span>
              <span class="x-trend-avatar" :class="'tone-' + avatarTone(forum.name)">{{ initialOf(forum.name) }}</span>
              <span class="x-trend-main">
                <span class="x-trend-name">{{ forum.name }}</span>
                <span class="x-trend-desc">{{ forum.description || '校园版块' }} · {{ forum.threadCount || 0 }} 帖</span>
              </span>
            </a>
          </li>
        </ul>
        <p v-else class="x-side-note">暂无版块</p>
      </section>

      <section class="x-card x-card--notice">
        <h3 class="x-card-title">
          <span class="x-card-icon"><UiIcon name="shield" :size="16" /></span>
          <span>校园公告</span>
        </h3>
        <ul class="x-notice-list">
          <li>
            <span class="notice-icon notice-icon--blue"><UiIcon name="heart" :size="14" /></span>
            <span>文明发言，尊重每一位同学。</span>
          </li>
          <li>
            <span class="notice-icon notice-icon--green"><UiIcon name="lock" :size="14" /></span>
            <span>不要发布他人的隐私信息。</span>
          </li>
          <li>
            <span class="notice-icon notice-icon--amber"><UiIcon name="users" :size="14" /></span>
            <span>遇到问题请联系校园墙管理员。</span>
          </li>
        </ul>
      </section>

      <p class="x-footer">© 南浔高级中学校园墙</p>
    </aside>
  `
};
