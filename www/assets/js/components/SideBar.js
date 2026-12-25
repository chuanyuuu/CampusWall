import { computed, ref, onMounted, onBeforeUnmount, watch } from 'vue';
import { appState } from '../core/store.js';
import { route } from '../core/router.js';
import { initialOf, displayName, roleLabel, avatarTone } from '../core/utils.js';
import { listForums } from '../services/forums.js';
import { closeDrawer } from '../core/ui.js';

export default {
  name: 'SideBar',
  setup: function () {
    const session = computed(function () { return appState.session; });
    const isHome = computed(function () { return route.path === '/' && route.query.tab !== 'forums' && route.query.sort !== 'hot' && route.query.tab !== 'following'; });
    const isHot = computed(function () { return route.path === '/' && route.query.sort === 'hot'; });
    const isFollowing = computed(function () { return route.path === '/' && route.query.tab === 'following'; });
    const isForums = computed(function () { return route.path === '/' && route.query.tab === 'forums'; });
    const isSearch = computed(function () { return route.path === '/search'; });
    const isMe = computed(function () { return route.path === '/me'; });
    const isAuth = computed(function () { return route.path === '/auth'; });
    const isMessages = computed(function () { return route.path.indexOf('/messages') === 0; });
    const isNotifications = computed(function () { return route.path === '/notifications'; });
    const name = computed(function () { return displayName(session.value); });
    const initial = computed(function () { return initialOf(name.value); });
    const avatarUrl = computed(function () { return session.value && session.value.user ? (session.value.user.avatarUrl || '') : ''; });

    const categories = ref([]);
    const catOpen = ref(true);
    const hotTags = ['校园', '社团', '考试', '食堂', '运动会', '吐槽'];

    const forumCount = computed(function () { return categories.value.length; });
    const threadCount = computed(function () {
      return categories.value.reduce(function (sum, f) { return sum + (Number(f.threadCount) || 0); }, 0);
    });

    function loadForums() {
      listForums().then(function (list) {
        categories.value = list || [];
      }).catch(function () {});
    }
    function onForumsChanged() { loadForums(); }

    watch(function () { return route.path; }, function () { closeDrawer(); });

    onMounted(function () {
      loadForums();
      window.addEventListener('cw:forums-changed', onForumsChanged);
    });
    onBeforeUnmount(function () {
      window.removeEventListener('cw:forums-changed', onForumsChanged);
    });

    return {
      session: session,
      isHome: isHome,
      isHot: isHot,
      isFollowing: isFollowing,
      isForums: isForums,
      isSearch: isSearch,
      isMe: isMe,
      isAuth: isAuth,
      isMessages: isMessages,
      isNotifications: isNotifications,
      name: name,
      initial: initial,
      avatarUrl: avatarUrl,
      roleLabel: roleLabel,
      avatarTone: avatarTone,
      categories: categories,
      catOpen: catOpen,
      hotTags: hotTags,
      forumCount: forumCount,
      threadCount: threadCount
    };
  },
  template: `
    <aside class="sidebar left-sidebar">
      <nav class="x-nav" aria-label="站内导航">
        <a class="x-nav-item" :class="{ active: isHome }" href="#/">
          <UiIcon name="home" :size="18" /><span>首页</span>
        </a>
        <a class="x-nav-item" :class="{ active: isHot }" href="#/?sort=hot">
          <UiIcon name="flame" :size="18" /><span>热门帖子</span>
        </a>
        <a class="x-nav-item" :class="{ active: isFollowing }" href="#/?tab=following">
          <UiIcon name="users" :size="18" /><span>关注内容</span>
        </a>
        <a class="x-nav-item" :class="{ active: isSearch }" href="#/search">
          <UiIcon name="compass" :size="18" /><span>发现 / 搜索</span>
        </a>
        <a class="x-nav-item" :class="{ active: isForums }" href="#/?tab=forums">
          <UiIcon name="grid" :size="18" /><span>全部版块</span>
        </a>
        <template v-if="session">
          <a class="x-nav-item" :class="{ active: isMessages }" href="#/messages">
            <UiIcon name="message" :size="18" /><span>我的私信</span>
          </a>
          <a class="x-nav-item" :class="{ active: isNotifications }" href="#/notifications">
            <UiIcon name="bell" :size="18" /><span>消息提醒</span>
          </a>
        </template>
      </nav>

      <div class="side-section">
        <div class="side-title">
          <span>分类</span>
          <button type="button" :class="{ collapsed: !catOpen }" :aria-expanded="catOpen ? 'true' : 'false'" aria-label="展开或折叠分类" @click="catOpen = !catOpen"><UiIcon name="chevronDown" :size="14" /></button>
        </div>
        <div class="side-sub" :class="{ collapsed: !catOpen }">
          <div>
            <a v-for="f in categories" :key="f.id" class="side-link" :href="'#/forum/' + f.id">
              <span class="dot"></span><span>{{ f.name }}</span><span class="nav-count">{{ f.threadCount || 0 }}</span>
            </a>
            <p v-if="!categories.length" class="side-note">加载中…</p>
          </div>
        </div>
      </div>

      <div class="side-section">
        <div class="side-title"><span>我的</span></div>
        <div>
          <a class="side-link" href="#/me?tab=favorites"><UiIcon name="bookmark" :size="15" /><span>我的收藏</span></a>
          <a class="side-link" href="#/me?tab=posts"><UiIcon name="edit" :size="15" /><span>我的帖子</span></a>
          <a class="side-link" href="#/me?tab=history"><UiIcon name="clock" :size="15" /><span>浏览历史</span></a>
        </div>
      </div>

      <div class="side-section">
        <div class="side-title"><span>社区</span></div>
        <p class="side-note">南浔高级中学校园墙 · {{ forumCount }} 个版块 · {{ threadCount }} 篇帖子</p>
        <div class="side-tags">
          <a v-for="tag in hotTags" :key="tag" class="side-tag" :href="'#/search?q=' + encodeURIComponent(tag)">#{{ tag }}</a>
        </div>
      </div>

      <a v-if="session" class="x-account" href="#/me?tab=posts">
        <span class="avatar" :class="'tone-' + avatarTone(name)">
          <img v-if="avatarUrl" class="avatar-img" :src="avatarUrl" alt="" />
          <template v-else>{{ initial }}</template>
        </span>
        <span class="x-account-meta">
          <strong>{{ name }}</strong>
          <span>{{ roleLabel(session.user.role) }}</span>
        </span>
      </a>
      <p v-else class="x-side-note">登录后可以发帖、点赞、收藏和评论。</p>
    </aside>
  `
};
