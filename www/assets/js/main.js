import { createApp } from 'vue';
import App from './app.js';
import { initRouter } from './core/router.js';
import { initStore } from './core/store.js';
import { initTheme } from './core/theme.js';
import { initRealtime } from './core/ws.js';
import { initButtonRipple } from './core/ripple.js';
import { initRevealObserver, initGlobalImageZoom } from './core/fx.js';
import ImageLightbox from './components/ImageLightbox.js';
import { getSession, tokenClaims, clearSession } from './core/storage.js';
import { refreshSession } from './core/http.js';

import UiIcon from './components/UiIcon.js';
import TopBar from './components/TopBar.js';
import MobileNav from './components/MobileNav.js';
import ComposeFab from './components/ComposeFab.js';
import SideBar from './components/SideBar.js';
import RightSidebar from './components/RightSidebar.js';
import ToastStack from './components/ToastStack.js';
import SearchBox from './components/SearchBox.js';
import CaptchaBox from './components/CaptchaBox.js';
import ThreadCard from './components/ThreadCard.js';
import InfiniteScroll from './components/InfiniteScroll.js';
import CreateForumModal from './components/CreateForumModal.js';
import DeleteForumModal from './components/DeleteForumModal.js';
import DeleteThreadModal from './components/DeleteThreadModal.js';
import BackToTop from './components/BackToTop.js';
import LinkText from './components/LinkText.js';
import LinkPreview from './components/LinkPreview.js';

const app = createApp(App);

app.component('UiIcon', UiIcon);
app.component('TopBar', TopBar);
app.component('MobileNav', MobileNav);
app.component('ComposeFab', ComposeFab);
app.component('SideBar', SideBar);
app.component('RightSidebar', RightSidebar);
app.component('ToastStack', ToastStack);
app.component('SearchBox', SearchBox);
app.component('CaptchaBox', CaptchaBox);
app.component('ThreadCard', ThreadCard);
app.component('InfiniteScroll', InfiniteScroll);
app.component('CreateForumModal', CreateForumModal);
app.component('DeleteForumModal', DeleteForumModal);
app.component('DeleteThreadModal', DeleteThreadModal);
app.component('BackToTop', BackToTop);
app.component('LinkText', LinkText);
app.component('LinkPreview', LinkPreview);
app.component('ImageLightbox', ImageLightbox);

initTheme();
initStore();
initRouter();
initRealtime();
initButtonRipple();
initRevealObserver();
initGlobalImageZoom();

(async function bootstrap() {
  try {
    const session = getSession();
    if (session) {
      const claims = session.accessToken ? tokenClaims(session.accessToken) : null;
      const valid = claims && claims.type === 'access' && claims.exp && claims.exp > Date.now() + 5000;
      if (!valid) {
        if (session.refreshToken) {
          try {
            await refreshSession();
          } catch (error) {
            clearSession();
          }
        } else {
          clearSession();
        }
      }
    }
  } catch (error) {
    console.error('[CampusWall] restore session failed', error);
  }
  app.mount('#app');
})();
