import { ref, computed, onMounted, watch } from 'vue';
import { appState, showToast } from '../core/store.js';
import { listForums } from '../services/forums.js';
import { getUserProfile, toggleFollow } from '../services/user.js';
import { listUserThreads, listUserLikes, listUserFavorites } from '../services/threads.js';
import { initialOf, avatarTone, roleLabel, formatDateTime } from '../core/utils.js';

const THREAD_LIMIT = 10;

const TAB_META = {
  posts: {
    title: '发布的帖子',
    sub: '在校园墙分享过的内容',
    emptyTitle: '还没有发布过帖子',
    emptyText: '这里暂时还没有内容。'
  },
  likes: {
    title: '点赞过的帖子',
    sub: '认可过的同学们的内容',
    emptyTitle: '还没有点赞过帖子',
    emptyText: '暂时没有点赞过的内容。'
  },
  favorites: {
    title: '收藏过的帖子',
    sub: '想反复阅读的内容',
    emptyTitle: '还没有收藏过帖子',
    emptyText: '暂时没有收藏过的内容。'
  }
};

export default {
  name: 'UserProfile',
  props: { route: { type: Object, default: function () { return {}; } } },
  setup: function (props) {
    const userId = computed(function () {
      const match = /^\/user\/([^/]+)$/.exec(props.route.path || '');
      return match ? decodeURIComponent(match[1]) : '';
    });
    const tab = computed(function () {
      const value = props.route.query && props.route.query.tab;
      return value === 'likes' || value === 'favorites' ? value : 'posts';
    });
    const meta = computed(function () { return TAB_META[tab.value] || TAB_META.posts; });
    const session = computed(function () { return appState.session; });
    const isSelf = computed(function () {
      return !!(session.value && session.value.user && String(session.value.user.userId) === String(userId.value));
    });

    const loggedIn = computed(function () {
      return !!(session.value && session.value.accessToken);
    });

    const followBusy = ref(false);
    const followLabel = computed(function () {
      const p = profile.value;
      if (!p) return '关注';
      if (p.isMutual) return '互相关注';
      if (p.isFollowing) return '已关注';
      if (p.followsMe) return '回关';
      return '关注';
    });

    async function onToggleFollow() {
      if (!profile.value || followBusy.value || isSelf.value) return;
      if (!loggedIn.value) {
        showToast('请先登录后再关注', 'info');
        location.hash = '#/auth?redirect=' + encodeURIComponent('/user/' + userId.value);
        return;
      }
      followBusy.value = true;
      try {
        const res = await toggleFollow(profile.value.id);
        profile.value.isFollowing = !!res.following;
        profile.value.followsMe = !!res.followsMe;
        profile.value.isMutual = !!res.mutual;
        profile.value.followerCount = res.followerCount;
        profile.value.followingCount = res.followingCount;
        if (res.mutual) showToast('已互相关注，可以随时私信聊天啦', 'success');
        else if (res.following) showToast(res.followsMe ? '已回关，现在互相关注了' : '已关注', 'success');
        else showToast('已取消关注', 'info');
      } catch (requestError) {
        showToast((requestError && requestError.message) || '操作失败，请稍后重试', 'error');
      } finally {
        followBusy.value = false;
      }
    }

    const profile = ref(null);
    const profileLoading = ref(true);
    const profileError = ref('');

    const forums = ref([]);
    const threads = ref([]);
    const loading = ref(false);
    const error = ref('');
    const loadingMore = ref(false);
    const hasMore = ref(false);
    let cursor = null;
    let requestSeq = 0;

    const forumNames = computed(function () {
      const map = {};
      forums.value.forEach(function (forum) { map[String(forum.id)] = forum.name; });
      return map;
    });

    function fetchPage(options) {
      if (tab.value === 'likes') return listUserLikes(userId.value, options);
      if (tab.value === 'favorites') return listUserFavorites(userId.value, options);
      return listUserThreads(userId.value, options);
    }

    async function loadThreads(reset) {
      if (!profile.value) return;
      const isReset = reset !== false;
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
        const items = await fetchPage({ limit: THREAD_LIMIT, cursor: isReset ? null : cursor });
        if (seq !== requestSeq) return;
        if (isReset) threads.value = items; else threads.value = threads.value.concat(items);
        hasMore.value = items.length === THREAD_LIMIT;
        if (items.length) {
          const last = items[items.length - 1];
          cursor = { createdAt: last.createdAt, id: last.id };
        }
      } catch (requestError) {
        if (seq !== requestSeq) return;
        if (isReset) {
          threads.value = [];
          error.value = (requestError && requestError.message) || '加载失败，请稍后重试';
        } else {
          showToast((requestError && requestError.message) || '加载更多失败', 'error');
        }
        hasMore.value = false;
      } finally {
        if (seq === requestSeq) {
          loading.value = false;
          loadingMore.value = false;
        }
      }
    }

    async function loadProfile() {
      profileLoading.value = true;
      profileError.value = '';
      profile.value = null;
      try {
        profile.value = await getUserProfile(userId.value);
      } catch (requestError) {
        profileError.value = requestError && requestError.status === 404
          ? '用户不存在或已注销'
          : ((requestError && requestError.message) || '主页加载失败，请稍后重试');
      } finally {
        profileLoading.value = false;
      }
      if (profile.value) {
        await loadThreads(true);
      } else {
        threads.value = [];
        loading.value = false;
      }
    }

    onMounted(function () {
      listForums().then(function (list) { forums.value = list; }).catch(function () {});
      loadProfile();
    });

    watch(tab, function () {
      if (profile.value) loadThreads(true);
    });

    return {
      loggedIn: loggedIn,
      followBusy: followBusy,
      followLabel: followLabel,
      onToggleFollow: onToggleFollow,
      userId: userId,
      tab: tab,
      meta: meta,
      session: session,
      isSelf: isSelf,
      profile: profile,
      profileLoading: profileLoading,
      profileError: profileError,
      threads: threads,
      loading: loading,
      error: error,
      loadingMore: loadingMore,
      hasMore: hasMore,
      forumNames: forumNames,
      loadProfile: loadProfile,
      loadThreads: loadThreads,
      initialOf: initialOf,
      avatarTone: avatarTone,
      roleLabel: roleLabel,
      formatDateTime: formatDateTime
    };
  },
  template: `
    <div class="page-shell">
      <div class="layout">
        <SideBar />
        <main class="center-column">
          <div class="detail-topbar">
            <a class="ghost-btn" href="#/"><UiIcon name="back" :size="18" /><span>返回论坛</span></a>
            <span class="muted-label">用户主页</span>
          </div>

          <div v-if="profileLoading" class="state-card">
            <span class="state-icon"><UiIcon name="user" :size="28" /></span>
            <p class="state-title">正在加载用户主页…</p>
          </div>

          <div v-else-if="!profile" class="state-card empty-state">
            <span class="state-icon"><UiIcon name="user" :size="28" /></span>
            <h2 class="state-title">用户不可用</h2>
            <p class="state-text">{{ profileError || '这个用户可能已注销或不存在。' }}</p>
            <a class="btn btn-primary" href="#/">回到论坛</a>
          </div>

          <template v-else>
            <section class="user-hero">
              <div class="user-cover" aria-hidden="true"></div>
              <div class="user-hero-body">
                <span class="avatar user-hero-avatar" :class="'tone-' + avatarTone(profile.username)">
                  <img v-if="profile.avatarUrl" class="avatar-img" :src="profile.avatarUrl" alt="头像" />
                  <template v-else>{{ initialOf(profile.username) }}</template>
                </span>
                <div class="user-hero-main">
                  <div class="user-hero-name">
                    <h1>{{ profile.username }}</h1>
                    <span v-if="profile.role >= 2" class="admin-badge admin-badge--detail" title="管理员">
                      <UiIcon name="shield" :size="13" /><span>管理员</span>
                    </span>
                    <span v-else class="badge badge--forum">{{ roleLabel(profile.role) }}</span>
                  </div>
                  <p class="user-hero-meta">ID #{{ profile.id }} · 加入于 {{ formatDateTime(profile.createdAt) }} · 粉丝 {{ profile.followerCount || 0 }} · 关注 {{ profile.followingCount || 0 }}</p>
                  <p class="user-hero-bio" :class="{ 'is-empty': !profile.bio }">{{ profile.bio || '这个人很神秘，还没有填写个人简介。' }}</p>
                </div>
                <a v-if="isSelf" class="ghost-btn user-hero-edit" href="#/me?tab=settings">
                  <UiIcon name="settings" :size="16" /><span>账号设置</span>
                </a>
                <div v-else class="user-hero-actions">
                  <button class="follow-btn" :class="{ 'is-following': profile.isFollowing, 'is-mutual': profile.isMutual }" type="button" :disabled="followBusy" :aria-pressed="profile.isFollowing ? 'true' : 'false'" @click="onToggleFollow">{{ followLabel }}</button>
                  <a v-if="loggedIn" class="ghost-btn user-hero-edit" :href="'#/messages/' + profile.id">
                    <UiIcon name="message" :size="16" /><span>私信</span>
                  </a>
                </div>
              </div>
            </section>

            <nav class="tab-nav" aria-label="用户内容分类">
              <a class="tab-link" :class="{ active: tab === 'posts' }" :href="'#/user/' + profile.id + '?tab=posts'">发布</a>
              <a class="tab-link" :class="{ active: tab === 'likes' }" :href="'#/user/' + profile.id + '?tab=likes'">点赞</a>
              <a class="tab-link" :class="{ active: tab === 'favorites' }" :href="'#/user/' + profile.id + '?tab=favorites'">收藏</a>
            </nav>

            <section class="section">
              <div class="section-head">
                <div>
                  <h2 class="section-title">{{ meta.title }}</h2>
                  <p class="section-sub">{{ meta.sub }}</p>
                </div>
                <button class="icon-btn" :class="{ spinning: loading }" type="button" aria-label="刷新" title="刷新" :disabled="loading" @click="loadThreads(true)">
                  <UiIcon name="refresh" :size="19" />
                </button>
              </div>

              <div v-if="loading" class="post-list" aria-hidden="true">
                <div v-for="n in 3" :key="n" class="post-row skeleton-card">
                  <span class="skeleton post-avatar"></span>
                  <span class="post-main">
                    <span class="skeleton skeleton-line" style="width: 32%"></span>
                    <span class="skeleton skeleton-line" style="width: 74%"></span>
                    <span class="skeleton skeleton-line skeleton-line--short" style="width: 44%"></span>
                  </span>
                </div>
              </div>

              <div v-else-if="error" class="state-card error-state">
                <span class="state-icon"><UiIcon name="alert" :size="28" /></span>
                <h3 class="state-title">加载失败</h3>
                <p class="state-text">{{ error }}</p>
                <button class="btn btn-primary" type="button" @click="loadThreads(true)">重新加载</button>
              </div>

              <template v-else-if="threads.length">
                <div class="post-list">
                  <ThreadCard v-for="thread in threads" :key="thread.id" :thread="thread" :forum-name="forumNames[String(thread.forumId)] || ''" />
                </div>
                <div v-if="loadingMore" class="infinite-loading" role="status" aria-live="polite">
                  <span class="spinner spinner--blue" aria-hidden="true"></span>
                  <span>正在加载更多…</span>
                </div>
                <InfiniteScroll :has-more="hasMore" :loading="loadingMore || loading" @intersect="loadThreads(false)" />
              </template>

              <div v-else class="state-card empty-state">
                <span class="state-icon"><UiIcon :name="tab === 'posts' ? 'edit' : (tab === 'likes' ? 'heart' : 'bookmark')" :size="28" /></span>
                <h3 class="state-title">{{ meta.emptyTitle }}</h3>
                <p class="state-text">{{ meta.emptyText }}</p>
              </div>
            </section>
          </template>
        </main>
        <RightSidebar />
      </div>
    </div>
  `
};
