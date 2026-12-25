import { computed, ref, watch } from 'vue';
import { initialOf, timeAgo, avatarTone } from '../core/utils.js';
import { appState, showToast } from '../core/store.js';
import { navigate } from '../core/router.js';
import { toggleLike, toggleFavorite } from '../services/threads.js';
import { burstParticles } from '../core/fx.js';

export default {
  name: 'ThreadCard',
  props: {
    thread: { type: Object, required: true },
    forumName: { type: String, default: '' },
    index: { type: Number, default: 0 }
  },
  setup: function (props) {
    const coverFailed = ref(false);
    const liked = ref(!!props.thread.isLiked);
    const favorited = ref(!!props.thread.isFavorited);
    const likeCount = ref(Number(props.thread.likeCount) || 0);
    const favCount = ref(Number(props.thread.favoriteCount) || 0);
    const likeBusy = ref(false);
    const favBusy = ref(false);

    watch(function () { return props.thread && props.thread.id; }, function () {
      coverFailed.value = false;
      liked.value = !!props.thread.isLiked;
      favorited.value = !!props.thread.isFavorited;
      likeCount.value = Number(props.thread.likeCount) || 0;
      favCount.value = Number(props.thread.favoriteCount) || 0;
    });
    watch(function () { return props.thread && props.thread.isLiked; }, function (v) { liked.value = !!v; });
    watch(function () { return props.thread && props.thread.likeCount; }, function (v) { likeCount.value = Number(v) || 0; });
    watch(function () { return props.thread && props.thread.isFavorited; }, function (v) { favorited.value = !!v; });

    const initial = computed(function () { return initialOf(props.thread.authorName || '匿'); });
    const cover = computed(function () {
      return props.thread.coverUrl && !coverFailed.value ? props.thread.coverUrl : '';
    });
    const authorHref = computed(function () {
      const thread = props.thread || {};
      if (thread.isAnonymous) return '';
      const id = Number(thread.authorId || 0);
      return id > 0 ? '#/user/' + id : '';
    });
    const hashtags = computed(function () {
      const text = String(props.thread.contentPreview || '') + ' ' + String(props.thread.title || '');
      const out = [];
      const re = /#([\u4e00-\u9fffA-Za-z0-9_]{1,16})/g;
      let m;
      while ((m = re.exec(text)) && out.length < 4) { if (out.indexOf(m[1]) < 0) out.push(m[1]); }
      return out;
    });
    const previewText = computed(function () {
      return String(props.thread.contentPreview || '').replace(/#[\u4e00-\u9fffA-Za-z0-9_]{1,16}\s*/g, '').trim();
    });
    const level = computed(function () {
      const id = Number(props.thread.authorId || 1);
      return 1 + (id * 7) % 6;
    });
    const hotScore = computed(function () { return (props.thread.likeCount || 0) * 3 + (props.thread.replyCount || 0) * 2; });
    const isHot = computed(function () { return hotScore.value >= 10; });
    const isBest = computed(function () { return (props.thread.likeCount || 0) >= 5 && (props.thread.replyCount || 0) >= 2; });
    const views = computed(function () {
      return 64 + (Number(props.thread.id) || 0) * 7 + (props.thread.likeCount || 0) * 31 + (props.thread.replyCount || 0) * 47;
    });

    function requireLogin() {
      if (appState.session && appState.session.accessToken) return true;
      showToast('请先登录后再操作', 'info');
      navigate('/auth', { redirect: '/thread/' + props.thread.id });
      return false;
    }
    async function onLike(event) {
      if (likeBusy.value || !requireLogin()) return;
      const btn = event && event.currentTarget ? event.currentTarget : null;
      likeBusy.value = true;
      try {
        const res = await toggleLike(props.thread.id);
        liked.value = !!res.liked;
        likeCount.value = Number(res.likeCount || 0);
        props.thread.isLiked = liked.value;
        props.thread.likeCount = likeCount.value;
        const anchor = btn ? btn.querySelector('.ui-icon') : null;
        if (liked.value) burstParticles(anchor || btn, { count: 10 });
      } catch (error) {
        showToast((error && error.message) || '操作失败', 'error');
      } finally { likeBusy.value = false; }
    }
    async function onFavorite() {
      if (favBusy.value || !requireLogin()) return;
      favBusy.value = true;
      try {
        const res = await toggleFavorite(props.thread.id);
        favorited.value = !!res.favorited;
        favCount.value = Number(res.favoriteCount || 0);
        props.thread.isFavorited = favorited.value;
        props.thread.favoriteCount = favCount.value;
        showToast(favorited.value ? '已收藏' : '已取消收藏', favorited.value ? 'success' : 'info');
      } catch (error) {
        showToast((error && error.message) || '操作失败', 'error');
      } finally { favBusy.value = false; }
    }
    function goThread() { navigate('/thread/' + props.thread.id); }
    async function onShare() {
      const url = location.origin + location.pathname.replace(/\/$/, '') + '#/thread/' + props.thread.id;
      const title = props.thread.title || '';
      const text = ('来自用户' + (props.thread.authorName || '匿名同学') + '的帖子：《' + title + '》\n来自南浔高级中学校园墙的帖子 ' + url);
      try {
        if (navigator.clipboard && window.isSecureContext) await navigator.clipboard.writeText(text);
        else {
          const ta = document.createElement('textarea');
          ta.value = text; ta.style.position = 'fixed'; ta.style.top = '-1000px';
          document.body.appendChild(ta); ta.select(); document.execCommand('copy'); document.body.removeChild(ta);
        }
        showToast('链接已复制，去分享给好友吧', 'success');
      } catch (error) { showToast('复制失败，请手动复制链接', 'error'); }
    }

    return {
      initial: initial,
      cover: cover,
      coverFailed: coverFailed,
      hashtags: hashtags,
      previewText: previewText,
      level: level,
      isHot: isHot,
      isBest: isBest,
      views: views,
      liked: liked,
      favorited: favorited,
      likeCount: likeCount,
      favCount: favCount,
      onLike: onLike,
      onFavorite: onFavorite,
      onShare: onShare,
      goThread: goThread,
      timeAgo: timeAgo,
      avatarTone: avatarTone,
      authorHref: authorHref
    };
  },
  template: `
    <article class="post-row reveal" :style="{ '--i': index }">
      <a v-if="authorHref" class="post-avatar-link" :href="authorHref" :aria-label="'查看 ' + (thread.authorName || '用户') + ' 的主页'">
        <span class="post-avatar" :class="'tone-' + avatarTone(thread.authorName || thread.id)">
          <img v-if="thread.authorAvatarUrl" class="avatar-img" :src="thread.authorAvatarUrl" alt="" loading="lazy" />
          <template v-else>{{ initial }}</template>
        </span>
      </a>
      <span v-else class="post-avatar" :class="'tone-' + avatarTone(thread.authorName || thread.id)">
        <img v-if="thread.authorAvatarUrl" class="avatar-img" :src="thread.authorAvatarUrl" alt="" loading="lazy" />
        <template v-else>{{ initial }}</template>
      </span>
      <div class="post-main">
        <div class="post-head">
          <a v-if="authorHref" class="post-author post-author-link" :href="authorHref">{{ thread.authorName || '匿名同学' }}</a>
          <strong v-else class="post-author">{{ thread.authorName || '匿名同学' }}</strong>
          <span class="post-level">Lv.{{ level }}</span>
          <span v-if="thread.isAdminAuthor" class="admin-badge post-admin-badge" title="管理员发布"><UiIcon name="shield" :size="12" /><span>管理员</span></span>
          <span v-if="isHot" class="post-flag post-flag--hot"><UiIcon name="flame" :size="11" /><span>热门</span></span>
          <span v-if="isBest" class="post-flag post-flag--best"><UiIcon name="star" :size="11" /><span>精华</span></span>
          <span v-if="thread.isAnonymous" class="post-tag">匿名</span>
          <span v-if="forumName" class="post-tag post-tag--forum">{{ forumName }}</span>
          <span class="post-time">{{ timeAgo(thread.createdAt) }}</span>
        </div>
        <a class="post-body-link" :href="'#/thread/' + thread.id">
          <span class="post-title">{{ thread.title }}</span>
          <span v-if="previewText" class="post-text">{{ previewText }}</span>
          <span v-if="cover" class="post-media">
            <img :src="cover" alt="帖子配图" loading="lazy" @error="coverFailed = true" />
          </span>
          <span v-if="hashtags.length" class="post-tags">
            <span v-for="tag in hashtags" :key="tag" class="post-hashtag">#{{ tag }}</span>
          </span>
        </a>
        <div class="post-actions">
          <button class="post-action" type="button" :aria-label="'评论 ' + (thread.replyCount || 0)" @click="goThread"><UiIcon name="comment" :size="18" /><span>{{ thread.replyCount || 0 }}</span></button>
          <button class="post-action" :class="{ 'is-liked': liked }" type="button" :aria-label="'点赞 ' + likeCount" :disabled="likeBusy" @click="onLike"><UiIcon name="heart" :size="18" /><span>{{ likeCount }}</span></button>
          <button class="post-action" :class="{ 'is-fav': favorited }" type="button" :aria-label="favorited ? '已收藏' : '收藏'" :disabled="favBusy" @click="onFavorite"><UiIcon name="bookmark" :size="18" /><span>{{ favorited ? '已收藏' : '收藏' }}</span></button>
          <button class="post-action" type="button" aria-label="分享" @click="onShare"><UiIcon name="share" :size="17" /><span>分享</span></button>
          <span class="post-views"><UiIcon name="eye" :size="14" /><span>{{ views }} 浏览</span></span>
        </div>
      </div>
    </article>
  `
};
