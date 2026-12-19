import { ref, reactive, computed, onMounted } from 'vue';
import { appState, showToast } from '../core/store.js';
import { navigate } from '../core/router.js';
import { initialOf, timeAgo, formatDateTime, stripAttachmentTokens, avatarTone } from '../core/utils.js';
import { listForums } from '../services/forums.js';
import {
  getThread,
  listReplies,
  createReply,
  toggleLike,
  toggleFavorite
} from '../services/threads.js';

const REPLIES_LIMIT = 50;

export default {
  name: 'ThreadDetail',
  props: { route: { type: Object, default: function () { return {}; } } },
  setup: function (props) {
    const threadId = computed(function () {
      const match = /^\/thread\/([^/]+)$/.exec(props.route.path || '');
      return match ? decodeURIComponent(match[1]) : '';
    });
    const session = computed(function () { return appState.session; });

    const thread = ref(null);
    const loading = ref(true);
    const error = ref('');
    const forums = ref([]);

    const replies = ref([]);
    const repliesLoading = ref(true);
    const repliesError = ref('');
    const repliesLoadingMore = ref(false);
    const repliesHasMore = ref(false);
    let repliesCursor = null;
    let replySeq = 0;

    const replyForm = reactive({ content: '', isAnonymous: false });
    const replyError = ref('');
    const replyParent = ref(null);
    const replySubmitting = ref(false);

    const likeBusy = ref(false);
    const favoriteBusy = ref(false);
    const showDeleteThread = ref(false);

    const forumName = computed(function () {
      if (!thread.value) return '';
      const found = forums.value.find(function (forum) {
        return String(forum.id) === String(thread.value.forumId);
      });
      return found ? found.name : '';
    });
    const forumHref = computed(function () {
      return thread.value && thread.value.forumId ? '#/forum/' + thread.value.forumId : '#/';
    });
    const loginHref = computed(function () {
      return '#/auth?redirect=' + encodeURIComponent('/thread/' + threadId.value);
    });
    const displayContent = computed(function () {
      return thread.value ? stripAttachmentTokens(thread.value.content) : '';
    });
    const attachments = computed(function () {
      return thread.value && Array.isArray(thread.value.attachments) ? thread.value.attachments : [];
    });
    const canDelete = computed(function () {
      if (!thread.value || !session.value) return false;
      if (typeof thread.value.canDelete === 'boolean') return thread.value.canDelete;
      const user = session.value.user || {};
      if (Number(user.role || 0) >= 2) return true;
      const userId = Number(user.userId || 0);
      return userId > 0 && Number(thread.value.authorId) === userId;
    });
    const authorHref = computed(function () {
      if (!thread.value || thread.value.isAnonymous) return '';
      const id = Number(thread.value.authorId || 0);
      return id > 0 ? '#/user/' + id : '';
    });

    function replyAuthorHref(reply) {
      if (!reply || reply.isAnonymous) return '';
      const id = Number(reply.userId || 0);
      return id > 0 ? '#/user/' + id : '';
    }

    function goLogin() {
      navigate('/auth', { redirect: '/thread/' + threadId.value });
    }

    async function loadThread() {
      try {
        thread.value = await getThread(threadId.value);
      } catch (requestError) {
        thread.value = null;
        error.value = (requestError && requestError.message) || '帖子加载失败';
      }
    }

    async function loadForums() {
      try {
        forums.value = await listForums();
      } catch (requestError) {
        forums.value = [];
      }
    }

    async function loadReplies(reset) {
      const isReset = reset !== false;
      if (!isReset && (repliesLoadingMore.value || !repliesHasMore.value)) return;
      if (isReset) {
        repliesLoading.value = true;
        repliesError.value = '';
        repliesCursor = null;
        repliesHasMore.value = false;
      } else {
        repliesLoadingMore.value = true;
      }

      const seq = ++replySeq;
      try {
        const items = await listReplies(threadId.value, {
          limit: REPLIES_LIMIT,
          cursor: isReset ? null : repliesCursor
        });
        if (seq !== replySeq) return;
        if (isReset) replies.value = items; else replies.value = replies.value.concat(items);
        repliesHasMore.value = items.length === REPLIES_LIMIT;
        if (items.length) {
          const last = items[items.length - 1];
          repliesCursor = { createdAt: last.createdAt, id: last.id };
        }
      } catch (requestError) {
        if (seq !== replySeq) return;
        if (isReset) {
          replies.value = [];
          repliesError.value = (requestError && requestError.message) || '评论加载失败';
        } else {
          showToast((requestError && requestError.message) || '加载更多评论失败', 'error');
        }
        repliesHasMore.value = false;
      } finally {
        if (seq === replySeq) {
          repliesLoading.value = false;
          repliesLoadingMore.value = false;
        }
      }
    }

    async function load() {
      loading.value = true;
      error.value = '';
      thread.value = null;
      repliesLoading.value = true;
      await Promise.all([loadThread(), loadForums()]);
      loading.value = false;
      if (thread.value) {
        await loadReplies(true);
      } else {
        repliesLoading.value = false;
      }
    }

    async function onToggleLike() {
      if (!session.value) {
        showToast('请先登录后再点赞', 'info');
        goLogin();
        return;
      }
      if (likeBusy.value || !thread.value) return;
      likeBusy.value = true;
      try {
        const result = await toggleLike(threadId.value);
        thread.value.isLiked = !!result.liked;
        thread.value.likeCount = Number(result.likeCount || 0);
      } catch (requestError) {
        if (requestError && requestError.status === 401) {
          showToast('登录已过期，请重新登录', 'info');
          goLogin();
        } else {
          showToast((requestError && requestError.message) || '操作失败，请稍后重试', 'error');
        }
      } finally {
        likeBusy.value = false;
      }
    }

    async function onToggleFavorite() {
      if (!session.value) {
        showToast('请先登录后再收藏', 'info');
        goLogin();
        return;
      }
      if (favoriteBusy.value || !thread.value) return;
      favoriteBusy.value = true;
      try {
        const result = await toggleFavorite(threadId.value);
        thread.value.isFavorited = !!result.favorited;
        thread.value.favoriteCount = Number(result.favoriteCount || 0);
      } catch (requestError) {
        if (requestError && requestError.status === 401) {
          showToast('登录已过期，请重新登录', 'info');
          goLogin();
        } else {
          showToast((requestError && requestError.message) || '操作失败，请稍后重试', 'error');
        }
      } finally {
        favoriteBusy.value = false;
      }
    }

    function startReply(reply) {
      if (!session.value) {
        showToast('请先登录后再回复', 'info');
        goLogin();
        return;
      }
      replyParent.value = reply;
      replyError.value = '';
    }

    function cancelReply() {
      replyParent.value = null;
    }

    async function submitReply() {
      if (replySubmitting.value) return;
      if (!session.value) {
        showToast('请先登录后再评论', 'info');
        goLogin();
        return;
      }
      const content = replyForm.content.trim();
      replyError.value = '';
      if (!content) {
        replyError.value = '请输入评论内容';
        return;
      }
      if (content.length > 2000) {
        replyError.value = '评论内容不能超过 2000 个字';
        return;
      }

      replySubmitting.value = true;
      try {
        await createReply(threadId.value, {
          content: content,
          isAnonymous: !!replyForm.isAnonymous,
          parentReplyId: replyParent.value ? replyParent.value.id : null
        });
        showToast('评论成功', 'success');
        replyForm.content = '';
        replyParent.value = null;
        await Promise.all([loadThread(), loadReplies(true)]);
      } catch (requestError) {
        if (requestError && requestError.status === 401) {
          showToast('登录已过期，请重新登录', 'info');
          goLogin();
        } else {
          replyError.value = (requestError && requestError.message) || '评论失败，请稍后重试';
        }
      } finally {
        replySubmitting.value = false;
      }
    }

    function parentLabel(reply) {
      if (!reply.parentReplyId) return '';
      const parent = replies.value.find(function (item) {
        return Number(item.id) === Number(reply.parentReplyId);
      });
      if (parent) return '回复 @' + (parent.authorName || '匿名同学');
      return '回复 #' + reply.parentReplyId;
    }

    function openDeleteThread() {
      if (!thread.value || !canDelete.value) return;
      showDeleteThread.value = true;
    }

    function handleThreadDeleted() {
      showDeleteThread.value = false;
      const forumId = thread.value && thread.value.forumId;
      navigate(forumId ? '/forum/' + forumId : '/');
    }

    onMounted(load);

    return {
      session: session,
      thread: thread,
      loading: loading,
      error: error,
      replies: replies,
      repliesLoading: repliesLoading,
      repliesError: repliesError,
      repliesLoadingMore: repliesLoadingMore,
      repliesHasMore: repliesHasMore,
      replyForm: replyForm,
      replyError: replyError,
      replyParent: replyParent,
      replySubmitting: replySubmitting,
      likeBusy: likeBusy,
      favoriteBusy: favoriteBusy,
      canDelete: canDelete,
      authorHref: authorHref,
      replyAuthorHref: replyAuthorHref,
      showDeleteThread: showDeleteThread,
      forumName: forumName,
      forumHref: forumHref,
      loginHref: loginHref,
      displayContent: displayContent,
      attachments: attachments,
      load: load,
      loadReplies: loadReplies,
      onToggleLike: onToggleLike,
      onToggleFavorite: onToggleFavorite,
      openDeleteThread: openDeleteThread,
      handleThreadDeleted: handleThreadDeleted,
      startReply: startReply,
      cancelReply: cancelReply,
      submitReply: submitReply,
      parentLabel: parentLabel,
      initialOf: initialOf,
      avatarTone: avatarTone,
      timeAgo: timeAgo,
      formatDateTime: formatDateTime
    };
  },
  template: `
    <div class="page-shell">
      <div class="layout">
        <SideBar />
        <main class="center-column">
        <div class="detail-topbar">
          <a class="ghost-btn" :href="forumHref"><UiIcon name="back" :size="18" /><span>{{ forumName ? ('返回' + forumName) : '返回论坛' }}</span></a>
          <div class="detail-actions">
            <button v-if="canDelete" class="ghost-btn detail-delete-btn" type="button" @click="openDeleteThread">
              <UiIcon name="trash" :size="17" /><span>删除</span>
            </button>
            <button class="ghost-btn" :class="{ spinning: loading }" type="button" :disabled="loading" @click="load">
              <UiIcon name="refresh" :size="18" /><span>刷新</span>
            </button>
          </div>
        </div>

        <div v-if="loading" class="state-card">
          <span class="state-icon"><UiIcon name="clock" :size="28" /></span>
          <p class="state-title">正在加载帖子…</p>
        </div>

        <div v-else-if="!thread" class="state-card empty-state">
          <span class="state-icon"><UiIcon name="alert" :size="28" /></span>
          <h2 class="state-title">帖子不可用</h2>
          <p class="state-text">{{ error || '帖子不存在或已被删除。' }}</p>
          <a class="btn btn-primary" href="#/">回到论坛</a>
        </div>

        <template v-else>
          <article class="thread-detail-card">
            <header class="thread-detail-head">
              <a v-if="authorHref" class="thread-avatar-link" :href="authorHref" :aria-label="'查看 ' + (thread.authorName || '用户') + ' 的主页'">
                <span class="thread-avatar thread-avatar--lg" :class="'tone-' + avatarTone(thread.authorName || thread.id)">{{ initialOf(thread.authorName || '匿') }}</span>
              </a>
              <span v-else class="thread-avatar thread-avatar--lg" :class="'tone-' + avatarTone(thread.authorName || thread.id)">{{ initialOf(thread.authorName || '匿') }}</span>
              <div class="thread-detail-meta">
                <div class="thread-detail-author">
                  <a v-if="authorHref" class="thread-author-link" :href="authorHref"><strong>{{ thread.authorName || '匿名同学' }}</strong></a>
                  <strong v-else>{{ thread.authorName || '匿名同学' }}</strong>
                  <span v-if="thread.isAdminAuthor" class="admin-badge admin-badge--detail" title="管理员发布">
                    <UiIcon name="shield" :size="13" /><span>管理员</span>
                  </span>
                  <span v-if="thread.isAnonymous" class="badge">匿名</span>
                </div>
                <div class="thread-detail-sub">
                  <span>{{ formatDateTime(thread.createdAt) }}</span>
                  <span v-if="forumName" class="dot">·</span>
                  <a v-if="forumName" class="forum-link" :href="forumHref">{{ forumName }}</a>
                </div>
              </div>
            </header>

            <h1 class="thread-detail-title">{{ thread.title }}</h1>
            <div class="thread-content">{{ displayContent }}</div>

            <div v-if="attachments.length" class="attachment-grid">
              <template v-for="attachment in attachments" :key="attachment.id">
                <a v-if="!String(attachment.mime || '').startsWith('image/')" class="attachment-file" :href="attachment.url" target="_blank" rel="noopener">
                  <UiIcon name="mail" :size="18" /><span>附件 {{ attachment.id }}</span>
                </a>
                <a v-else class="attachment-image" :href="attachment.url" target="_blank" rel="noopener">
                  <img :src="attachment.url" :alt="'附件 ' + attachment.id" loading="lazy" />
                </a>
              </template>
            </div>

            <div class="thread-actions">
              <a class="action-btn" href="#replies">
                <UiIcon name="comment" :size="18" /><span>{{ thread.replyCount || 0 }}</span>
              </a>
              <button class="action-btn" :class="{ active: thread.isLiked }" type="button" :disabled="likeBusy" @click="onToggleLike" :aria-label="thread.isLiked ? '取消点赞' : '点赞'">
                <UiIcon name="heart" :size="18" />
                <span class="action-count">{{ thread.likeCount || 0 }}</span>
              </button>
              <button class="action-btn" :class="{ active: thread.isFavorited }" type="button" :disabled="favoriteBusy" @click="onToggleFavorite" :aria-label="thread.isFavorited ? '取消收藏' : '收藏'">
                <UiIcon name="bookmark" :size="18" />
                <span class="action-count">{{ thread.favoriteCount || 0 }}</span>
              </button>
            </div>
          </article>

          <section id="replies" class="section replies-section">
            <div class="section-head">
              <div>
                <h2 class="section-title">评论</h2>
                <p class="section-sub">{{ thread.replyCount || 0 }} 条评论</p>
              </div>
            </div>

            <section class="reply-composer card">
              <template v-if="session">
                <div v-if="replyParent" class="reply-target">
                  <span>回复 <strong>{{ replyParent.authorName || '匿名同学' }}</strong></span>
                  <button class="text-btn" type="button" @click="cancelReply">取消</button>
                </div>
                <textarea v-model="replyForm.content" class="textarea" rows="3" maxlength="2000" placeholder="写下你的评论……" @input="replyError = ''"></textarea>
                <div class="reply-composer-foot">
                  <label class="remember-row">
                    <input v-model="replyForm.isAnonymous" type="checkbox" />
                    <span class="checkbox-ui" aria-hidden="true"></span>
                    <span>匿名评论</span>
                  </label>
                  <span v-if="replyError" class="field-error">{{ replyError }}</span>
                  <span class="char-counter">{{ replyForm.content.length }}/2000</span>
                  <button class="btn btn-primary" type="button" :disabled="replySubmitting" @click="submitReply">
                    <span v-if="replySubmitting" class="spinner" aria-hidden="true"></span>
                    <span>{{ replySubmitting ? '发送中...' : '发表评论' }}</span>
                  </button>
                </div>
              </template>
              <div v-else class="login-prompt">
                <p>登录后参与评论</p>
                <a class="btn btn-primary" :href="loginHref">去登录</a>
              </div>
            </section>

            <div v-if="repliesLoading" class="reply-list" aria-hidden="true">
              <div v-for="n in 2" :key="n" class="reply-card skeleton-card">
                <span class="skeleton reply-avatar"></span>
                <span class="reply-body">
                  <span class="skeleton skeleton-line" style="width: 30%"></span>
                  <span class="skeleton skeleton-line" style="width: 82%"></span>
                </span>
              </div>
            </div>

            <div v-else-if="repliesError" class="state-card error-state">
              <span class="state-icon"><UiIcon name="alert" :size="28" /></span>
              <h3 class="state-title">评论加载失败</h3>
              <p class="state-text">{{ repliesError }}</p>
              <button class="btn btn-primary" type="button" @click="loadReplies(true)">重新加载</button>
            </div>

            <template v-else-if="replies.length">
              <div class="reply-list">
              <article v-for="(reply, index) in replies" :key="reply.id" class="reply-card" :style="{ '--i': index }">
                <a v-if="replyAuthorHref(reply)" class="reply-avatar-link" :href="replyAuthorHref(reply)" :aria-label="'查看 ' + (reply.authorName || '用户') + ' 的主页'">
                  <span class="reply-avatar" :class="'tone-' + avatarTone(reply.authorName || reply.id)">{{ initialOf(reply.authorName || '匿') }}</span>
                </a>
                <span v-else class="reply-avatar" :class="'tone-' + avatarTone(reply.authorName || reply.id)">{{ initialOf(reply.authorName || '匿') }}</span>
                <div class="reply-body">
                  <div class="reply-meta">
                    <a v-if="replyAuthorHref(reply)" class="reply-author-link" :href="replyAuthorHref(reply)"><strong>{{ reply.authorName || '匿名同学' }}</strong></a>
                    <strong v-else>{{ reply.authorName || '匿名同学' }}</strong>
                    <span v-if="reply.isAnonymous" class="badge">匿名</span>
                    <span v-if="reply.parentReplyId" class="reply-parent-tag">{{ parentLabel(reply) }}</span>
                    <span class="reply-time">· {{ timeAgo(reply.createdAt) }}</span>
                  </div>
                  <p class="reply-content">{{ reply.content }}</p>
                  <div class="reply-actions">
                    <button class="text-btn" type="button" @click="startReply(reply)">回复</button>
                  </div>
                </div>
              </article>
              </div>
              <div v-if="repliesLoadingMore" class="infinite-loading" role="status" aria-live="polite">
                <span class="spinner spinner--blue" aria-hidden="true"></span>
                <span>正在加载更多评论…</span>
              </div>
              <InfiniteScroll :has-more="repliesHasMore" :loading="repliesLoadingMore || repliesLoading" @intersect="loadReplies(false)" />
            </template>

            <div v-else class="state-card empty-state">
              <span class="state-icon"><UiIcon name="comment" :size="28" /></span>
              <h3 class="state-title">还没有评论</h3>
              <p class="state-text">来抢占第一条评论吧。</p>
            </div>
          </section>
        </template>
        </main>
        <RightSidebar />
      </div>
      <DeleteThreadModal :open="showDeleteThread" :thread="thread" @close="showDeleteThread = false" @deleted="handleThreadDeleted" />
    </div>
  `
};
