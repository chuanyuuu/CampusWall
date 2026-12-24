import { computed, watch } from 'vue';
import { route } from './core/router.js';
import ForumHome from './pages/ForumHome.js';
import ForumDetail from './pages/ForumDetail.js';
import ThreadDetail from './pages/ThreadDetail.js';
import ThreadCreate from './pages/ThreadCreate.js';
import MyActivity from './pages/MyActivity.js';
import UserProfile from './pages/UserProfile.js';
import SearchPage from './pages/SearchPage.js';
import AuthPage from './pages/AuthPage.js';
import NotFound from './pages/NotFound.js';
import { drawerOpen, closeDrawer } from './core/ui.js';
import MessagesPage from './pages/MessagesPage.js';
import NotificationsPage from './pages/NotificationsPage.js';

const App = {
  name: 'App',
  setup: function () {
    const currentView = computed(function () {
      const path = route.path;
      if (path === '/' || path === '') return ForumHome;
      if (path === '/auth') return AuthPage;
      if (path === '/new') return ThreadCreate;
      if (path === '/me') return MyActivity;
      if (/^\/user\/[^/]+$/.test(path)) return UserProfile;
      if (path === '/search') return SearchPage;
      if (path === '/messages' || /^\/messages\/[^/]+$/.test(path)) return MessagesPage;
      if (path === '/notifications') return NotificationsPage;
      if (/^\/thread\/[^/]+$/.test(path)) return ThreadDetail;
      if (/^\/forum\/[^/]+$/.test(path)) return ForumDetail;
      return NotFound;
    });

    const viewKey = computed(function () {
      return route.path;
    });

    watch(function () { return route.path; }, function () { closeDrawer(); });

    return {
      drawerOpen: drawerOpen,
      closeDrawer: closeDrawer,
      route: route,
      currentView: currentView,
      viewKey: viewKey
    };
  },
  template: `
    <div class="app-root" :class="{ 'is-auth': route.path === '/auth', 'drawer-open': drawerOpen }">
      <button class="drawer-backdrop" type="button" aria-label="关闭菜单" @click="closeDrawer"></button>
      <TopBar />
      <transition name="page" mode="out-in">
        <component :is="currentView" :key="viewKey" :route="route" />
      </transition>
      <ComposeFab />
      <BackToTop />
      <MobileNav />
      <ToastStack />
      <ImageLightbox />
    </div>
  `
};

export default App;
