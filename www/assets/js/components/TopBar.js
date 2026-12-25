import { computed, ref, onMounted, onBeforeUnmount, watch } from 'vue';
import { appState, handleLogout } from '../core/store.js';
import { route } from '../core/router.js';
import { navigate } from '../core/router.js';
import { currentTheme, toggleTheme } from '../core/theme.js';
import { initialOf, displayName, roleLabel, avatarTone } from '../core/utils.js';
import { rtState } from '../core/ws.js';
import { openDrawer } from '../core/ui.js';
import { searchThreads } from '../services/threads.js';
import { searchUsers, getUserDetail } from '../services/user.js';
import { updateSessionAvatar } from '../core/storage.js';

export default {
  name: 'TopBar',
  setup: function () {
    const menuOpen = ref(false);
    const menuRef = ref(null);
    const session = computed(function () { return appState.session; });
    const isAuthPage = computed(function () { return route.path === '/auth'; });
    const isDark = computed(function () { return currentTheme.value === 'dark'; });
    const loginHref = computed(function () {
      const path = route.path;
      if (!path || path === '/' || path === '/auth') return '#/auth';
      const query = new URLSearchParams(route.query).toString();
      const fullPath = path + (query ? '?' + query : '');
      return '#/auth?redirect=' + encodeURIComponent(fullPath);
    });
    const initial = computed(function () { return initialOf(displayName(session.value)); });
    const avatarUrl = computed(function () { return session.value && session.value.user ? (session.value.user.avatarUrl || '') : ''; });
    const name = computed(function () { return displayName(session.value); });
    const profileHref = computed(function () {
      return session.value && session.value.user ? '#/user/' + session.value.user.userId : '#/';
    });

    /* 顶栏导航 */
    const isHot = computed(function () { return route.path === '/' && route.query.sort === 'hot'; });
    const isFollowingTab = computed(function () { return route.path === '/' && route.query.tab === 'following'; });
    const isHomeActive = computed(function () {
      return route.path === '/' && !isHot.value && !isFollowingTab.value && route.query.tab !== 'forums';
    });
    const isDiscover = computed(function () { return route.path === '/search' || route.path === '/discover'; });

    /* 搜索建议 */
    const searchRef = ref(null);
    const searchKeyword = ref('');
    const searchOpen = ref(false);
    const suggestThreads = ref([]);
    const suggestUsers = ref([]);
    let searchTimer = 0;
    let searchSeq = 0;

    function submitSearch() {
      const q = searchKeyword.value.trim();
      if (!q) return;
      searchOpen.value = false;
      navigate('/search', { q: q });
    }
    function goThread(id) { searchOpen.value = false; searchKeyword.value = ''; navigate('/thread/' + id); }
    function goUser(id) { searchOpen.value = false; searchKeyword.value = ''; navigate('/user/' + id); }
    function goSearchAll() { submitSearch(); }

    watch(searchKeyword, function (value) {
      window.clearTimeout(searchTimer);
      const q = String(value || '').trim();
      if (!q) { suggestThreads.value = []; suggestUsers.value = []; return; }
      searchTimer = window.setTimeout(async function () {
        const seq = ++searchSeq;
        try {
          const results = await Promise.all([
            searchThreads(q, { limit: 4 }).catch(function () { return []; }),
            searchUsers(q).catch(function () { return []; })
          ]);
          if (seq !== searchSeq) return;
          suggestThreads.value = (results[0] || []).slice(0, 4);
          suggestUsers.value = (results[1] || []).slice(0, 3);
        } catch (error) { /* ignore */ }
      }, 200);
    });

    function toggleMenu() { menuOpen.value = !menuOpen.value; }
    function onDocumentClick(event) {
      if (menuOpen.value && menuRef.value && !menuRef.value.contains(event.target)) menuOpen.value = false;
      if (searchOpen.value && searchRef.value && !searchRef.value.contains(event.target)) searchOpen.value = false;
    }
    function onSearchKeydown(event) {
      if (event.key === 'Escape') { searchOpen.value = false; }
    }

    onMounted(function () {
      document.addEventListener('click', onDocumentClick);
      document.addEventListener('keydown', onSearchKeydown);
    });
    onBeforeUnmount(function () {
      document.removeEventListener('click', onDocumentClick);
      document.removeEventListener('keydown', onSearchKeydown);
      window.clearTimeout(searchTimer);
    });
    watch(function () { return route.path; }, function () { menuOpen.value = false; searchOpen.value = false; });
    watch(session, function () { menuOpen.value = false; });

    // 顶栏 / 侧栏共享当前用户头像：登录后拉取一次账号详情，上传头像后 session 也会立即更新。
    watch(function () {
      return session.value && session.value.user ? session.value.user.userId : null;
    }, async function (userId) {
      if (!userId) return;
      try {
        const profile = await getUserDetail(userId);
        updateSessionAvatar(profile && profile.avatarUrl ? profile.avatarUrl : '');
      } catch (error) { /* 保留本地已缓存的头像 */ }
    }, { immediate: true });

    return {
      avatarUrl: avatarUrl,
      session: session,
      name: name,
      initial: initial,
      isAuthPage: isAuthPage,
      isDark: isDark,
      toggleTheme: toggleTheme,
      loginHref: loginHref,
      profileHref: profileHref,
      menuOpen: menuOpen,
      menuRef: menuRef,
      toggleMenu: toggleMenu,
      handleLogout: handleLogout,
      roleLabel: roleLabel,
      avatarTone: avatarTone,
      rtState: rtState,
      openDrawer: openDrawer,
      isHomeActive: isHomeActive,
      isDiscover: isDiscover,
      isHot: isHot,
      isFollowingTab: isFollowingTab,
      searchRef: searchRef,
      searchKeyword: searchKeyword,
      searchOpen: searchOpen,
      suggestThreads: suggestThreads,
      suggestUsers: suggestUsers,
      submitSearch: submitSearch,
      goThread: goThread,
      goUser: goUser,
      goSearchAll: goSearchAll
    };
  },
  template: `
    <header class="topbar" :class="{ 'topbar--auth': isAuthPage }">
      <div class="topbar-inner">
        <button v-if="!isAuthPage" class="topbar-icon-btn topbar-burger" type="button" aria-label="打开导航菜单" @click="openDrawer"><UiIcon name="menu" :size="20" /></button>
        <a class="brand" href="#/" aria-label="南浔高级中学校园墙首页">
          <img class="brand-mark" src="./assets/images/school-logo.png" alt="" aria-hidden="true" />
          <span class="brand-title">南浔高级中学校园墙</span>
        </a>

        <nav v-if="!isAuthPage" class="topnav" aria-label="主导航">
          <a class="topnav-link" :class="{ active: isHomeActive }" href="#/">首页</a>
          <a class="topnav-link" :class="{ active: isDiscover }" href="#/search">发现</a>
          <a class="topnav-link" :class="{ active: isHot }" href="#/?sort=hot">热门</a>
          <a class="topnav-link" :class="{ active: isFollowingTab }" href="#/?tab=following">关注</a>
        </nav>

        <div v-if="!isAuthPage" class="topbar-search" ref="searchRef" @focusin="searchOpen = true">
          <SearchBox v-model="searchKeyword" placeholder="搜索帖子、话题、同学…" @submit="submitSearch" />
          <transition name="pop">
            <div v-if="searchOpen" class="suggest-panel" role="listbox">
              <template v-if="searchKeyword.trim()">
                <div v-if="suggestThreads.length" class="suggest-group-label">帖子</div>
                <button v-for="t in suggestThreads" :key="'t' + t.id" type="button" class="suggest-item" @click="goThread(t.id)">
                  <UiIcon name="message" :size="15" /><span>{{ t.title }}</span>
                </button>
                <div v-if="suggestUsers.length" class="suggest-group-label">同学</div>
                <button v-for="u in suggestUsers" :key="'u' + u.id" type="button" class="suggest-item" @click="goUser(u.id)">
                  <UiIcon name="user" :size="15" /><span>@{{ u.username }}</span>
                </button>
                <button type="button" class="suggest-item" @click="goSearchAll">
                  <UiIcon name="search" :size="15" /><span>搜索「{{ searchKeyword.trim() }}」</span><span class="sub">回车</span>
                </button>
              </template>
              <template v-else>
                <div class="suggest-group-label">试试搜索</div>
                <button type="button" class="suggest-item" @click="searchKeyword = '校园'; searchOpen = true"><UiIcon name="flame" :size="15" /><span>校园</span></button>
                <button type="button" class="suggest-item" @click="searchKeyword = '社团'; searchOpen = true"><UiIcon name="users" :size="15" /><span>社团</span></button>
                <button type="button" class="suggest-item" @click="searchKeyword = '考试'; searchOpen = true"><UiIcon name="edit" :size="15" /><span>考试</span></button>
              </template>
            </div>
          </transition>
        </div>

        <div class="topbar-actions">
          <button class="theme-toggle" type="button" :aria-label="isDark ? '切换到浅色模式' : '切换到深色模式'" :title="isDark ? '切换到浅色模式' : '切换到深色模式'" @click="toggleTheme">
            <UiIcon :name="isDark ? 'sun' : 'moon'" :size="18" />
          </button>
          <a v-if="isAuthPage" class="ghost-pill" href="#/">返回论坛</a>
          <template v-else>
            <template v-if="session">
              <a class="topbar-icon-btn" href="#/messages" aria-label="私信" title="私信">
                <UiIcon name="message" :size="19" />
                <span v-if="rtState.unreadMessages > 0" class="topbar-badge">{{ rtState.unreadMessages > 99 ? '99+' : rtState.unreadMessages }}</span>
              </a>
              <a class="topbar-icon-btn" href="#/notifications" aria-label="消息提醒" title="消息提醒">
                <UiIcon name="bell" :size="19" />
                <span v-if="rtState.unreadNotifications > 0" class="topbar-badge">{{ rtState.unreadNotifications > 99 ? '99+' : rtState.unreadNotifications }}</span>
              </a>
            </template>
            <div v-if="session" class="user-menu" ref="menuRef">
              <button class="user-chip" type="button" aria-haspopup="menu" :aria-expanded="menuOpen ? 'true' : 'false'" @click.stop="toggleMenu">
                <span class="avatar" :class="'tone-' + avatarTone(name)">
                  <img v-if="avatarUrl" class="avatar-img" :src="avatarUrl" alt="" />
                  <template v-else>{{ initial }}</template>
                </span>
                <span class="user-chip-name">{{ name }}</span>
                <UiIcon name="chevronDown" :size="16" />
              </button>
              <transition name="pop">
                <div v-if="menuOpen" class="user-dropdown" role="menu">
                  <div class="user-dropdown-head">
                    <span class="avatar avatar-lg" :class="'tone-' + avatarTone(name)">
                      <img v-if="avatarUrl" class="avatar-img" :src="avatarUrl" alt="" />
                      <template v-else>{{ initial }}</template>
                    </span>
                    <div class="user-dropdown-meta">
                      <strong>{{ name }}</strong>
                      <span>{{ roleLabel(session.user.role) }} · ID {{ session.user.userId }}</span>
                    </div>
                  </div>
                  <a class="dropdown-item" :href="profileHref" role="menuitem"><UiIcon name="user" :size="18" /><span>我的主页</span></a>
                  <a class="dropdown-item" href="#/messages" role="menuitem"><UiIcon name="message" :size="18" /><span>我的私信</span></a>
                  <a class="dropdown-item" href="#/notifications" role="menuitem"><UiIcon name="bell" :size="18" /><span>消息提醒</span></a>
                  <a class="dropdown-item" href="#/me?tab=posts" role="menuitem"><UiIcon name="edit" :size="18" /><span>我的帖子</span></a>
                  <a class="dropdown-item" href="#/me?tab=likes" role="menuitem"><UiIcon name="heart" :size="18" /><span>我的点赞</span></a>
                  <a class="dropdown-item" href="#/me?tab=favorites" role="menuitem"><UiIcon name="bookmark" :size="18" /><span>我的收藏</span></a>
                  <a class="dropdown-item" href="#/me?tab=settings" role="menuitem"><UiIcon name="settings" :size="18" /><span>账号设置</span></a>
                  <div class="dropdown-divider"></div>
                  <button class="dropdown-item dropdown-item--danger" type="button" role="menuitem" @click="handleLogout"><UiIcon name="logout" :size="18" /><span>退出登录</span></button>
                </div>
              </transition>
            </div>
            <a v-else class="login-circle" :href="loginHref">登录</a>
          </template>
        </div>
      </div>
    </header>
  `
};
