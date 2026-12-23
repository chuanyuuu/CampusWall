import { computed, ref, onMounted, onBeforeUnmount, watch } from 'vue';
import { appState, handleLogout } from '../core/store.js';
import { route } from '../core/router.js';
import { currentTheme, toggleTheme } from '../core/theme.js';
import { initialOf, displayName, roleLabel, avatarTone } from '../core/utils.js';
import { rtState } from '../core/ws.js';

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
    const name = computed(function () { return displayName(session.value); });
    const profileHref = computed(function () {
      return session.value && session.value.user ? '#/user/' + session.value.user.userId : '#/';
    });

    function toggleMenu() { menuOpen.value = !menuOpen.value; }
    function onDocumentClick(event) {
      if (menuOpen.value && menuRef.value && !menuRef.value.contains(event.target)) {
        menuOpen.value = false;
      }
    }

    onMounted(function () { document.addEventListener('click', onDocumentClick); });
    onBeforeUnmount(function () { document.removeEventListener('click', onDocumentClick); });
    watch(function () { return route.path; }, function () { menuOpen.value = false; });
    watch(session, function () { menuOpen.value = false; });

    return {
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
      rtState: rtState
    };
  },
  template: `
    <header class="topbar" :class="{ 'topbar--auth': isAuthPage }">
      <div class="topbar-inner">
        <a class="brand" href="#/" aria-label="南浔高级中学校园墙首页">
          <img class="brand-mark" src="./assets/images/school-logo.png" alt="" aria-hidden="true" />
          <span class="brand-title">南浔高级中学校园墙</span>
        </a>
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
                <span class="avatar" :class="'tone-' + avatarTone(name)">{{ initial }}</span>
                <span class="user-chip-name">{{ name }}</span>
                <UiIcon name="chevronDown" :size="16" />
              </button>
              <transition name="pop">
                <div v-if="menuOpen" class="user-dropdown" role="menu">
                  <div class="user-dropdown-head">
                    <span class="avatar avatar-lg" :class="'tone-' + avatarTone(name)">{{ initial }}</span>
                    <div class="user-dropdown-meta">
                      <strong>{{ name }}</strong>
                      <span>{{ roleLabel(session.user.role) }} · ID {{ session.user.userId }}</span>
                    </div>
                  </div>
                  <a class="dropdown-item" :href="profileHref" role="menuitem">
                    <UiIcon name="user" :size="18" />
                    <span>我的主页</span>
                  </a>
                  <a class="dropdown-item" href="#/messages" role="menuitem">
                    <UiIcon name="message" :size="18" />
                    <span>我的私信</span>
                  </a>
                  <a class="dropdown-item" href="#/notifications" role="menuitem">
                    <UiIcon name="bell" :size="18" />
                    <span>消息提醒</span>
                  </a>
                  <a class="dropdown-item" href="#/me?tab=posts" role="menuitem">
                    <UiIcon name="edit" :size="18" />
                    <span>我的帖子</span>
                  </a>
                  <a class="dropdown-item" href="#/me?tab=likes" role="menuitem">
                    <UiIcon name="heart" :size="18" />
                    <span>我的点赞</span>
                  </a>
                  <a class="dropdown-item" href="#/me?tab=favorites" role="menuitem">
                    <UiIcon name="bookmark" :size="18" />
                    <span>我的收藏</span>
                  </a>
                  <a class="dropdown-item" href="#/me?tab=settings" role="menuitem">
                    <UiIcon name="settings" :size="18" />
                    <span>账号设置</span>
                  </a>
                  <div class="dropdown-divider"></div>
                  <button class="dropdown-item dropdown-item--danger" type="button" role="menuitem" @click="handleLogout">
                    <UiIcon name="logout" :size="18" />
                    <span>退出登录</span>
                  </button>
                </div>
              </transition>
            </div>
            <a v-else class="login-circle" :href="loginHref" aria-label="登录">登录</a>
          </template>
        </div>
      </div>
    </header>
  `
};
