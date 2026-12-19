import { computed } from 'vue';
import { appState } from '../core/store.js';
import { route } from '../core/router.js';

export default {
  name: 'MobileNav',
  setup: function () {
    const session = computed(function () { return appState.session; });
    const hidden = computed(function () { return route.path === '/auth' || route.path === '/new'; });
    const isHome = computed(function () { return route.path === '/' && route.query.tab !== 'forums'; });
    const isForums = computed(function () { return route.path === '/' && route.query.tab === 'forums'; });
    const isSearch = computed(function () { return route.path === '/search'; });
    const isMe = computed(function () { return route.path === '/me'; });
    const isAuth = computed(function () { return route.path === '/auth'; });

    return {
      session: session,
      hidden: hidden,
      isHome: isHome,
      isForums: isForums,
      isSearch: isSearch,
      isMe: isMe,
      isAuth: isAuth
    };
  },
  template: `
    <nav v-if="!hidden" class="bottom-nav" aria-label="移动端导航">
      <a class="bottom-nav-item" :class="{ active: isHome }" href="#/" aria-label="首页">
        <UiIcon name="home" :size="26" />
      </a>
      <a class="bottom-nav-item" :class="{ active: isSearch }" href="#/search" aria-label="搜索">
        <UiIcon name="search" :size="26" />
      </a>
      <a class="bottom-nav-item" :class="{ active: isForums }" href="#/?tab=forums" aria-label="版块">
        <UiIcon name="grid" :size="26" />
      </a>
      <a v-if="session" class="bottom-nav-item" :class="{ active: isMe }" href="#/me?tab=posts" aria-label="我的">
        <UiIcon name="user" :size="26" />
      </a>
      <a v-else class="bottom-nav-item" :class="{ active: isAuth }" href="#/auth" aria-label="登录">
        <UiIcon name="login" :size="26" />
      </a>
    </nav>
  `
};
