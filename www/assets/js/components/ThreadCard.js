import { computed, ref, watch } from 'vue';
import { initialOf, timeAgo, avatarTone } from '../core/utils.js';

export default {
  name: 'ThreadCard',
  props: {
    thread: { type: Object, required: true },
    forumName: { type: String, default: '' }
  },
  setup: function (props) {
    const coverFailed = ref(false);
    watch(function () { return props.thread && props.thread.id; }, function () { coverFailed.value = false; });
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
    return {
      initial: initial,
      cover: cover,
      coverFailed: coverFailed,
      timeAgo: timeAgo,
      avatarTone: avatarTone,
      authorHref: authorHref
    };
  },
  template: `
    <article class="post-row">
      <a v-if="authorHref" class="post-avatar-link" :href="authorHref" :aria-label="'查看 ' + (thread.authorName || '用户') + ' 的主页'">
        <span class="post-avatar" :class="'tone-' + avatarTone(thread.authorName || thread.id)">{{ initial }}</span>
      </a>
      <span v-else class="post-avatar" :class="'tone-' + avatarTone(thread.authorName || thread.id)">{{ initial }}</span>
      <div class="post-main">
        <div class="post-head">
          <a v-if="authorHref" class="post-author post-author-link" :href="authorHref">{{ thread.authorName || '匿名同学' }}</a>
          <strong v-else class="post-author">{{ thread.authorName || '匿名同学' }}</strong>
          <span v-if="thread.isAdminAuthor" class="admin-badge post-admin-badge" title="管理员发布">
            <UiIcon name="shield" :size="12" /><span>管理员</span>
          </span>
          <span v-if="thread.isAnonymous" class="post-tag">匿名</span>
          <span v-if="forumName" class="post-tag post-tag--forum">{{ forumName }}</span>
          <span class="post-time">· {{ timeAgo(thread.createdAt) }}</span>
        </div>
        <a class="post-body-link" :href="'#/thread/' + thread.id">
          <span class="post-title">{{ thread.title }}</span>
          <span v-if="thread.contentPreview" class="post-text">{{ thread.contentPreview }}</span>
          <span v-if="cover" class="post-media">
            <img :src="cover" alt="帖子配图" loading="lazy" @error="coverFailed = true" />
          </span>
          <span class="post-actions">
            <span class="post-action" :aria-label="'评论 ' + (thread.replyCount || 0)"><UiIcon name="comment" :size="18" /><span>{{ thread.replyCount || 0 }}</span></span>
            <span class="post-action" :class="{ liked: thread.isLiked }" :aria-label="'点赞 ' + (thread.likeCount || 0)"><UiIcon name="heart" :size="18" /><span>{{ thread.likeCount || 0 }}</span></span>
            <span class="post-action" :class="{ saved: thread.isFavorited }" :aria-label="thread.isFavorited ? '已收藏' : '收藏'"><UiIcon name="bookmark" :size="18" /></span>
          </span>
        </a>
      </div>
    </article>
  `
};
