import { computed } from 'vue';
import { appState } from '../core/store.js';
import { route } from '../core/router.js';
import { initialOf, displayName, roleLabel, avatarTone } from '../core/utils.js';

export default {
  name: 'SideBar',
  setup: function () {
    const session = computed(function () { return appState.session; });
    const isHome = computed(function () { return route.path === '/' && route.query.tab !== 'forums'; });
    const isForums = computed(function () { return route.path === '/' && route.query.tab === 'forums'; });
    const isSearch = computed(function () { return route.path === '/search'; });
    const isMe = computed(function () { return route.path === '/me'; });
    const isAuth = computed(function () { return route.path === '/auth'; });
    const name = computed(function () { return displayName(session.value); });
    const initial = computed(function () { return initialOf(name.value); });

    return {
      session: session,
      isHome: isHome,
      isForums: isForums,
      isSearch: isSearch,
      isMe: isMe,
      isAuth: isAuth,
      name: name,
      initial: initial,
      roleLabel: roleLabel,
      avatarTone: avatarTone
    };
  },
  template: `
    <aside class="sidebar left-sidebar">
      <nav class="x-nav" aria-label="站内导航">
        <a class="x-nav-item" :class="{ active: isHome }" href="#/">
          <UiIcon name="home" :size="20" />
          <span>首页</span>
        </a>
        <a class="x-nav-item" :class="{ active: isSearch }" href="#/search">
          <UiIcon name="search" :size="20" />
          <span>搜索</span>
        </a>
        <a class="x-nav-item" :class="{ active: isForums }" href="#/?tab=forums">
          <UiIcon name="grid" :size="20" />
          <span>版块</span>
        </a>
        <a v-if="session" class="x-nav-item" :class="{ active: isMe }" href="#/me?tab=posts">
          <UiIcon name="user" :size="20" />
          <span>我的</span>
        </a>
        <a v-else class="x-nav-item" :class="{ active: isAuth }" href="#/auth">
          <UiIcon name="login" :size="20" />
          <span>登录</span>
        </a>
      </nav>

      <a v-if="session" class="x-account" href="#/me?tab=posts">
        <span class="avatar" :class="'tone-' + avatarTone(name)">{{ initial }}</span>
        <span class="x-account-meta">
          <strong>{{ name }}</strong>
          <span>{{ roleLabel(session.user.role) }}</span>
        </span>
      </a>
      <p v-else class="x-side-note">登录后可以发帖、点赞、收藏和评论。</p>
    </aside>
  `
};
