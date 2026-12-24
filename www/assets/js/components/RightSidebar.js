import { ref, computed, onMounted, onBeforeUnmount } from 'vue';
import { navigate } from '../core/router.js';
import { initialOf, avatarTone } from '../core/utils.js';
import { listForums } from '../services/forums.js';
import { listThreads } from '../services/threads.js';
import { searchUsers, toggleFollow } from '../services/user.js';
import { showToast } from '../core/store.js';

export default {
  name: 'RightSidebar',
  setup: function () {
    const forums = ref([]);
    const threads = ref([]);
    const users = ref([]);
    const followed = ref({});
    const followBusy = ref({});

    const hotThreads = computed(function () {
      return threads.value.slice().sort(function (a, b) {
        return ((b.likeCount || 0) * 3 + (b.replyCount || 0) * 2) - ((a.likeCount || 0) * 3 + (a.replyCount || 0) * 2);
      }).slice(0, 5);
    });
    const maxScore = computed(function () {
      if (!hotThreads.value.length) return 1;
      return Math.max(1, hotThreads.value.reduce(function (m, t) {
        return Math.max(m, (t.likeCount || 0) * 3 + (t.replyCount || 0) * 2);
      }, 1));
    });
    const activeUsers = computed(function () { return users.value.slice(0, 4); });
    const suggestUsers = computed(function () { return users.value.slice(4, 8); });

    const stats = computed(function () {
      const now = Math.floor(Date.now() / 1000);
      let today = 0, likes = 0, replies = 0;
      threads.value.forEach(function (t) {
        if (Math.abs(now - Number(t.createdAt || 0)) < 86400) today += 1;
        likes += Number(t.likeCount) || 0;
        replies += Number(t.replyCount) || 0;
      });
      return {
        forums: forums.value.length,
        threads: forums.value.reduce(function (s, f) { return s + (Number(f.threadCount) || 0); }, 0),
        today: today,
        interactions: likes + replies
      };
    });

    function scoreOf(t) { return (t.likeCount || 0) * 3 + (t.replyCount || 0) * 2; }
    function barWidth(t) { return Math.max(8, Math.round(scoreOf(t) / maxScore.value * 100)) + '%'; }

    async function onFollow(u) {
      if (followBusy.value[u.id]) return;
      followBusy.value = Object.assign({}, followBusy.value, { [u.id]: true });
      try {
        const res = await toggleFollow(u.id);
        followed.value = Object.assign({}, followed.value, { [u.id]: !!res.following });
        showToast(res.following ? '已关注 ' + u.username : '已取消关注 ' + u.username, 'success');
      } catch (error) {
        showToast((error && error.message) || '操作失败', 'error');
      } finally {
        followBusy.value = Object.assign({}, followBusy.value, { [u.id]: false });
      }
    }

    function loadForums() {
      listForums().then(function (list) { forums.value = list || []; }).catch(function () {});
    }
    function loadThreads() {
      listThreads({ limit: 20 }).then(function (list) { threads.value = list || []; }).catch(function () {});
    }
    function loadUsers() {
      searchUsers('').then(function (list) { users.value = list || []; }).catch(function () {});
    }
    function onForumsChanged() { loadForums(); }

    onMounted(function () {
      loadForums(); loadThreads(); loadUsers();
      window.addEventListener('cw:forums-changed', onForumsChanged);
    });
    onBeforeUnmount(function () {
      window.removeEventListener('cw:forums-changed', onForumsChanged);
    });

    return {
      forums: forums,
      threads: threads,
      users: users,
      hotThreads: hotThreads,
      activeUsers: activeUsers,
      suggestUsers: suggestUsers,
      stats: stats,
      followed: followed,
      followBusy: followBusy,
      barWidth: barWidth,
      scoreOf: scoreOf,
      onFollow: onFollow,
      initialOf: initialOf,
      avatarTone: avatarTone
    };
  },
  template: `
    <aside class="sidebar right-sidebar">
      <section class="x-card">
        <h3 class="x-card-title"><span class="x-card-icon"><UiIcon name="flame" :size="15" /></span><span>热门话题排行榜</span></h3>
        <ul v-if="hotThreads.length" class="x-trend-list">
          <li v-for="(t, i) in hotThreads" :key="t.id">
            <a class="x-trend-row" :href="'#/thread/' + t.id">
              <span class="rank-num" :class="{ top: i < 3 }">{{ i + 1 }}</span>
              <span class="x-trend-main">
                <span class="x-trend-name">{{ t.title }}</span>
                <span class="x-trend-desc">{{ t.likeCount || 0 }} 赞 · {{ t.replyCount || 0 }} 评论</span>
                <span class="rank-bar" :style="{ width: barWidth(t) }"></span>
              </span>
            </a>
          </li>
        </ul>
        <p v-else class="x-side-note">暂无热门话题</p>
      </section>

      <section class="x-card">
        <h3 class="x-card-title"><span class="x-card-icon"><UiIcon name="users" :size="15" /></span><span>活跃用户</span></h3>
        <div v-if="activeUsers.length">
          <a v-for="u in activeUsers" :key="u.id" class="user-mini" :href="'#/user/' + u.id">
            <span class="avatar" :class="'tone-' + avatarTone(u.username)">{{ initialOf(u.username) }}</span>
            <span class="user-mini-main">
              <span class="user-mini-name">{{ u.username }}</span>
              <span class="user-mini-sub">校园墙活跃同学</span>
            </span>
            <UiIcon name="chevronRight" :size="15" />
          </a>
        </div>
        <p v-else class="x-side-note">暂无用户</p>
      </section>

      <section class="x-card">
        <h3 class="x-card-title"><span class="x-card-icon"><UiIcon name="shield" :size="15" /></span><span>社区公告</span></h3>
        <ul class="x-notice-list">
          <li><span class="notice-icon notice-icon--blue"><UiIcon name="heart" :size="14" /></span><span>文明发言，尊重每一位同学。</span></li>
          <li><span class="notice-icon notice-icon--green"><UiIcon name="lock" :size="14" /></span><span>不要发布他人的隐私信息。</span></li>
          <li><span class="notice-icon notice-icon--amber"><UiIcon name="users" :size="14" /></span><span>遇到问题请联系校园墙管理员。</span></li>
        </ul>
      </section>

      <section v-if="suggestUsers.length" class="x-card">
        <h3 class="x-card-title"><span class="x-card-icon"><UiIcon name="sparkles" :size="15" /></span><span>推荐关注</span></h3>
        <div v-for="u in suggestUsers" :key="u.id" class="user-mini">
          <a class="avatar" :class="'tone-' + avatarTone(u.username)" :href="'#/user/' + u.id">{{ initialOf(u.username) }}</a>
          <span class="user-mini-main">
            <span class="user-mini-name">{{ u.username }}</span>
            <span class="user-mini-sub">同校同学</span>
          </span>
          <button class="mini-follow-btn" type="button" :disabled="followBusy[u.id]" @click="onFollow(u)">{{ followed[u.id] ? '已关注' : '关注' }}</button>
        </div>
      </section>

      <section class="x-card">
        <h3 class="x-card-title"><span class="x-card-icon"><UiIcon name="clock" :size="15" /></span><span>社区实时数据</span></h3>
        <div class="stat-grid">
          <div class="stat-cell"><div class="stat-num">{{ stats.threads }}</div><div class="stat-label">帖子总数</div></div>
          <div class="stat-cell"><div class="stat-num">{{ stats.forums }}</div><div class="stat-label">版块数量</div></div>
          <div class="stat-cell"><div class="stat-num">{{ stats.today }}</div><div class="stat-label">今日新帖</div></div>
          <div class="stat-cell"><div class="stat-num">{{ stats.interactions }}</div><div class="stat-label">互动数</div></div>
        </div>
      </section>
    </aside>
  `
};
