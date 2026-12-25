import { ref, reactive, computed, onMounted, onBeforeUnmount, nextTick } from 'vue';
import { appState, showToast } from '../core/store.js';
import { navigate } from '../core/router.js';
import { firstLink } from '../core/linkify.js';
import { renderMarkdown } from '../core/markdown.js';
import { burstParticles } from '../core/fx.js';
import { findMentionTrigger, insertMention } from '../core/mention.js';
import { searchUsers } from '../services/user.js';
import { initialOf, timeAgo, formatDateTime, stripAttachmentTokens, avatarTone } from '../core/utils.js';
import { listForums } from '../services/forums.js';
import {
  getThread,
  listReplies,
  createReply,
  deleteReply as deleteReplyRequest,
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
    const replyDeletingId = ref(0);

    const likeBusy = ref(false);
    const favoriteBusy = ref(false);
    const showDeleteThread = ref(false);

    /* 分享：生成帖子链接，复制或调系统分享 */
    const shareOpen = ref(false);
    const shareWrapRef = ref(null);
    const canNativeShare = typeof navigator !== 'undefined' && typeof navigator.share === 'function';
    const shareUrl = computed(function () {
      if (!thread.value) return '';
      const loc = window.location;
      const path = loc.pathname === '/' ? '/' : loc.pathname.replace(/\/$/, '');
      return loc.origin + path + '#/thread/' + encodeURIComponent(threadId.value);
    });
    function toggleShareMenu() { shareOpen.value = !shareOpen.value; }
    function closeShareMenu() { shareOpen.value = false; }
    function onShareDocClick(event) {
      if (!shareOpen.value) return;
      const wrap = shareWrapRef.value;
      if (wrap && !wrap.contains(event.target)) shareOpen.value = false;
    }
    function copyTextFallback(text) {
      try {
        const ta = document.createElement('textarea');
        ta.value = text;
        ta.setAttribute('readonly', '');
        ta.style.position = 'fixed';
        ta.style.top = '-1000px';
        ta.style.opacity = '0';
        document.body.appendChild(ta);
        ta.select();
        const ok = document.execCommand('copy');
        document.body.removeChild(ta);
        return ok;
      } catch (error) { return false; }
    }
    async function copyShareLink() {
      const url = shareUrl.value;
      if (!url) return;
      const title = (thread.value && thread.value.title ? String(thread.value.title).trim() : '');
      const author = (thread.value && thread.value.authorName ? String(thread.value.authorName).trim() : '') || '匿名同学';
      const text = '来自用户' + author + '的帖子：《' + title + '》\n来自南浔高级中学校园墙的帖子 ' + url;
      let ok = false;
      try {
        if (navigator.clipboard && window.isSecureContext) {
          await navigator.clipboard.writeText(text);
          ok = true;
        }
      } catch (error) { ok = false; }
      if (!ok) ok = copyTextFallback(text);
      if (ok) showToast('链接已复制，去分享给好友吧', 'success');
      else showToast('复制失败，请长按链接手动复制', 'error');
      shareOpen.value = false;
    }
    async function nativeShare() {
      const url = shareUrl.value;
      if (!canNativeShare || !url) return;
      try {
        await navigator.share({
          title: (thread.value && thread.value.title) || '南浔高级中学校园墙',
          text: '来自用户' + ((thread.value && thread.value.authorName) || '匿名同学') + '的帖子，来自南浔高级中学校园墙的帖子',
          url: url
        });
        shareOpen.value = false;
      } catch (error) {
        if (error && error.name === 'AbortError') return;
        showToast('系统分享不可用，已改为复制链接', 'info');
        await copyShareLink();
      }
    }

    /* 抖音式折叠：回复默认收起，点「展开 N 条回复」才显示 */
    const expandedReplyIds = ref(new Set());

    /* 底部悬浮评论输入条（B 站 / 抖音式，始终固定在底部） */
    /* @ 提及：输入 @ 弹出候选用户 */
    const mentionOpen = ref(false);
    const mentionItems = ref([]);
    const mentionIndex = ref(0);
    const mentionStart = ref(0);
    let mentionSeq = 0;
    let mentionTimer = 0;
    function closeMention() {
      window.clearTimeout(mentionTimer);
      mentionOpen.value = false;
      mentionItems.value = [];
      mentionIndex.value = 0;
    }
    async function loadMentionUsers(query) {
      const seq = ++mentionSeq;
      try {
        const users = await searchUsers(query);
        if (seq !== mentionSeq) return;
        mentionItems.value = users || [];
        mentionIndex.value = 0;
        mentionOpen.value = mentionItems.value.length > 0;
      } catch (error) {
        if (seq === mentionSeq) closeMention();
      }
    }
    function detectMention(el) {
      const trigger = findMentionTrigger(el.value, el.selectionStart);
      if (!trigger) { closeMention(); return; }
      mentionStart.value = trigger.start;
      window.clearTimeout(mentionTimer);
      mentionTimer = window.setTimeout(function () { loadMentionUsers(trigger.query); }, 160);
    }
    function onDockInput(event) {
      replyError.value = '';
      detectMention(event.target);
    }
    function onDockBlur() {
      window.setTimeout(function () { closeMention(); }, 160);
    }
    function pickMention(user) {
      if (!user) return;
      const el = document.querySelector('.comment-dock-input');
      const cursor = el ? el.selectionStart : replyForm.content.length;
      const res = insertMention(replyForm.content, mentionStart.value, cursor, user.username);
      replyForm.content = res.text;
      closeMention();
      nextTick(function () {
        if (!el) return;
        el.focus();
        el.setSelectionRange(res.cursor, res.cursor);
      });
    }
    function onDockKeydown(event) {
      if (mentionOpen.value && mentionItems.value.length) {
        if (event.key === 'ArrowDown') { event.preventDefault(); mentionIndex.value = (mentionIndex.value + 1) % mentionItems.value.length; return; }
        if (event.key === 'ArrowUp') { event.preventDefault(); mentionIndex.value = (mentionIndex.value - 1 + mentionItems.value.length) % mentionItems.value.length; return; }
        if (event.key === 'Enter' && !event.isComposing) { event.preventDefault(); pickMention(mentionItems.value[mentionIndex.value]); return; }
        if (event.key === 'Escape') { event.preventDefault(); closeMention(); return; }
      }
      if (event.key !== 'Enter') return;
      if (event.isComposing || event.keyCode === 229) return;
      event.preventDefault();
      submitReply();
    }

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
    const threadPreviewLink = computed(function () { return firstLink(displayContent.value); });
    const contentHtml = computed(function () { return renderMarkdown(displayContent.value); });
    async function onContentClick(event) {
      const target = event.target && event.target.closest ? event.target.closest('[data-mention]') : null;
      if (!target) return;
      const name = target.getAttribute('data-mention') || '';
      if (!name) return;
      try {
        const users = await searchUsers(name);
        const exact = (users || []).find(function (u) { return String(u.username).toLowerCase() === name.toLowerCase(); });
        if (exact) { navigate('/user/' + exact.id); return; }
      } catch (error) { /* ignore */ }
      showToast('没有找到用户 @' + name, 'info');
    }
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

    const replyThreads = computed(function () {
      const list = Array.isArray(replies.value) ? replies.value : [];
      const byId = new Map();
      list.forEach(function (item) { byId.set(Number(item.id), item); });
      function rootOf(item) {
        let current = item;
        let guard = 0;
        while (current && current.parentReplyId && guard < 100) {
          const parent = byId.get(Number(current.parentReplyId));
          if (!parent) break;
          current = parent;
          guard++;
        }
        return current;
      }
      const groups = new Map();
      list.forEach(function (item) {
        const root = rootOf(item);
        const key = Number(root.id);
        let group = groups.get(key);
        if (!group) {
          group = { root: root, replies: [] };
          groups.set(key, group);
        }
        if (root !== item) group.replies.push(item);
      });
      return Array.from(groups.values());
    });

    function toggleReplies(replyId) {
      const id = Number(replyId);
      const next = new Set(expandedReplyIds.value);
      if (next.has(id)) next.delete(id); else next.add(id);
      expandedReplyIds.value = next;
    }

    function isRepliesExpanded(replyId) {
      return expandedReplyIds.value.has(Number(replyId));
    }

    function expandThreadForReply(replyId) {
      const list = Array.isArray(replies.value) ? replies.value : [];
      const byId = new Map();
      list.forEach(function (item) { byId.set(Number(item.id), item); });
      let current = byId.get(Number(replyId));
      let guard = 0;
      while (current && current.parentReplyId && guard < 100) {
        const parent = byId.get(Number(current.parentReplyId));
        if (!parent) break;
        current = parent;
        guard++;
      }
      if (!current) return;
      const next = new Set(expandedReplyIds.value);
      next.add(Number(current.id));
      expandedReplyIds.value = next;
    }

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
        if (result.liked) {
          const btn = document.querySelector('.thread-actions .action-btn[aria-label*="点赞"] .ui-icon') || document.querySelector('.thread-actions .action-btn');
          burstParticles(btn, { count: 12 });
        }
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
      window.requestAnimationFrame(function () {
        const input = document.querySelector('.comment-dock-input');
        if (input) input.focus();
      });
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
      const parentReply = replyParent.value;
      try {
        await createReply(threadId.value, {
          content: content,
          isAnonymous: !!replyForm.isAnonymous,
          parentReplyId: parentReply ? parentReply.id : null
        });
        showToast('评论成功', 'success');
        replyForm.content = '';
        replyParent.value = null;
        await Promise.all([loadThread(), loadReplies(true)]);
        if (parentReply) expandThreadForReply(parentReply.id);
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

    async function deleteReply(reply) {
      if (!reply || !reply.canDelete || replyDeletingId.value) return;
      if (!session.value) {
        showToast('请先登录后再删除评论', 'info');
        goLogin();
        return;
      }
      if (!window.confirm('确定删除这条评论吗？')) return;
      replyDeletingId.value = Number(reply.id);
      try {
        const result = await deleteReplyRequest(reply.id);
        showToast('评论已删除', 'success');
        if (thread.value && result && typeof result.replyCount === 'number') {
          thread.value.replyCount = result.replyCount;
        }
        if (replyParent.value && Number(replyParent.value.id) === Number(reply.id)) {
          replyParent.value = null;
        }
        await loadReplies(true);
      } catch (requestError) {
        if (requestError && requestError.status === 401) {
          showToast('登录已过期，请重新登录', 'info');
          goLogin();
        } else {
          showToast((requestError && requestError.message) || '删除评论失败，请稍后重试', 'error');
        }
      } finally {
        replyDeletingId.value = 0;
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

    onMounted(function () {
      load();
      document.addEventListener('click', onShareDocClick);
    });
    onBeforeUnmount(function () {
      document.removeEventListener('click', onShareDocClick);
    });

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
      replyDeletingId: replyDeletingId,
      replyThreads: replyThreads,
      onDockKeydown: onDockKeydown,
      onDockInput: onDockInput,
      onDockBlur: onDockBlur,
      mentionOpen: mentionOpen,
      mentionItems: mentionItems,
      mentionIndex: mentionIndex,
      pickMention: pickMention,
      shareOpen: shareOpen,
      shareWrapRef: shareWrapRef,
      shareUrl: shareUrl,
      canNativeShare: canNativeShare,
      toggleShareMenu: toggleShareMenu,
      copyShareLink: copyShareLink,
      nativeShare: nativeShare,
      threadPreviewLink: threadPreviewLink,
      contentHtml: contentHtml,
      onContentClick: onContentClick,
      toggleReplies: toggleReplies,
      isRepliesExpanded: isRepliesExpanded,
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
      deleteReply: deleteReply,
      parentLabel: parentLabel,
      initialOf: initialOf,
      avatarTone: avatarTone,
      timeAgo: timeAgo,
      formatDateTime: formatDateTime
    };
  },
  template: `
    <div class="page-shell thread-page">
      <div class="layout">
        <SideBar />
        <main class="center-column">
        <div class="detail-topbar">
          <a class="ghost-btn" :href="forumHref"><UiIcon name="back" :size="18" /><span>{{ forumName ? ('返回' + forumName) : '返回论坛' }}</span></a>
          <div class="detail-actions">
            <div class="share-wrap" ref="shareWrapRef">
              <button class="ghost-btn" type="button" aria-haspopup="menu" :aria-expanded="shareOpen ? 'true' : 'false'" @click.stop="toggleShareMenu">
                <UiIcon name="send" :size="15" /><span>分享</span>
              </button>
              <transition name="pop">
                <div v-if="shareOpen" class="share-menu" role="menu">
                  <p class="share-menu-title">分享这篇帖子</p>
                  <div class="share-link">{{ shareUrl }}</div>
                  <button class="share-item" type="button" role="menuitem" @click.stop="copyShareLink">
                    <UiIcon name="copy" :size="15" /><span>复制链接</span>
                  </button>
                  <button v-if="canNativeShare" class="share-item" type="button" role="menuitem" @click.stop="nativeShare">
                    <UiIcon name="share" :size="15" /><span>系统分享…</span>
                  </button>
                </div>
              </transition>
            </div>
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
                <span class="thread-avatar thread-avatar--lg" :class="'tone-' + avatarTone(thread.authorName || thread.id)">
                  <img v-if="thread.authorAvatarUrl" class="avatar-img" :src="thread.authorAvatarUrl" alt="" loading="lazy" />
                  <template v-else>{{ initialOf(thread.authorName || '匿') }}</template>
                </span>
              </a>
              <span v-else class="thread-avatar thread-avatar--lg" :class="'tone-' + avatarTone(thread.authorName || thread.id)">
                <img v-if="thread.authorAvatarUrl" class="avatar-img" :src="thread.authorAvatarUrl" alt="" loading="lazy" />
                <template v-else>{{ initialOf(thread.authorName || '匿') }}</template>
              </span>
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
            <div class="thread-content md-preview" v-html="contentHtml" @click="onContentClick"></div>
            <LinkPreview v-if="threadPreviewLink" :url="threadPreviewLink" />

            <div v-if="attachments.length" class="attachment-grid">
              <template v-for="attachment in attachments" :key="attachment.id">
                <div v-if="String(attachment.mime || '').startsWith('video/')" class="attachment-video-wrap">
                  <video class="attachment-video" :src="attachment.url" controls playsinline preload="metadata"></video>
                  <a class="attachment-video-download" :href="attachment.url" target="_blank" rel="noopener">在新标签页打开 / 下载视频</a>
                </div>
                <a v-else-if="String(attachment.mime || '').startsWith('image/')" class="attachment-image" :href="attachment.url" target="_blank" rel="noopener">
                  <img :src="attachment.url" :alt="attachment.filename || ('附件 ' + attachment.id)" loading="lazy" />
                </a>
                <a v-else class="attachment-file" :href="attachment.url" target="_blank" rel="noopener">
                  <UiIcon name="mail" :size="18" /><span>{{ attachment.filename || ('附件 ' + attachment.id) }}</span>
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
              <article v-for="(threadItem, index) in replyThreads" :key="threadItem.root.id" class="reply-card reply-card--root" :style="{ '--i': index }">
                <a v-if="replyAuthorHref(threadItem.root)" class="reply-avatar-link" :href="replyAuthorHref(threadItem.root)" :aria-label="'查看 ' + (threadItem.root.authorName || '用户') + ' 的主页'">
                  <span class="reply-avatar" :class="'tone-' + avatarTone(threadItem.root.authorName || threadItem.root.id)">
                    <img v-if="threadItem.root.authorAvatarUrl" class="avatar-img" :src="threadItem.root.authorAvatarUrl" alt="" loading="lazy" />
                    <template v-else>{{ initialOf(threadItem.root.authorName || '匿') }}</template>
                  </span>
                </a>
                <span v-else class="reply-avatar" :class="'tone-' + avatarTone(threadItem.root.authorName || threadItem.root.id)">
                  <img v-if="threadItem.root.authorAvatarUrl" class="avatar-img" :src="threadItem.root.authorAvatarUrl" alt="" loading="lazy" />
                  <template v-else>{{ initialOf(threadItem.root.authorName || '匿') }}</template>
                </span>
                <div class="reply-body">
                  <div class="reply-meta">
                    <a v-if="replyAuthorHref(threadItem.root)" class="reply-author-link" :href="replyAuthorHref(threadItem.root)"><strong>{{ threadItem.root.authorName || '匿名同学' }}</strong></a>
                    <strong v-else>{{ threadItem.root.authorName || '匿名同学' }}</strong>
                    <span v-if="threadItem.root.isAnonymous" class="badge">匿名</span>
                    <span v-if="threadItem.root.parentReplyId" class="reply-parent-tag">{{ parentLabel(threadItem.root) }}</span>
                    <span class="reply-time">· {{ timeAgo(threadItem.root.createdAt) }}</span>
                  </div>
                  <p class="reply-content"><LinkText :text="threadItem.root.content" /></p>
                  <div class="reply-actions">
                    <button class="text-btn" type="button" @click="startReply(threadItem.root)">回复</button>
                    <button v-if="threadItem.root.canDelete" class="text-btn reply-delete-btn" type="button" aria-label="删除评论" :disabled="replyDeletingId === threadItem.root.id" @click="deleteReply(threadItem.root)">{{ replyDeletingId === threadItem.root.id ? '删除中…' : '删除' }}</button>
                  </div>

                  <div v-if="threadItem.replies.length" class="reply-fold">
                    <button v-if="!isRepliesExpanded(threadItem.root.id)" class="reply-expand-btn" type="button" :aria-expanded="false" @click="toggleReplies(threadItem.root.id)">
                      <span>展开 {{ threadItem.replies.length }} 条回复</span>
                      <UiIcon name="chevronDown" :size="14" />
                    </button>
                    <template v-else>
                      <div class="reply-children">
                        <div v-for="child in threadItem.replies" :key="child.id" class="reply-child">
                          <a v-if="replyAuthorHref(child)" class="reply-avatar-link" :href="replyAuthorHref(child)" :aria-label="'查看 ' + (child.authorName || '用户') + ' 的主页'">
                            <span class="reply-avatar reply-avatar--sm" :class="'tone-' + avatarTone(child.authorName || child.id)">
                              <img v-if="child.authorAvatarUrl" class="avatar-img" :src="child.authorAvatarUrl" alt="" loading="lazy" />
                              <template v-else>{{ initialOf(child.authorName || '匿') }}</template>
                            </span>
                          </a>
                          <span v-else class="reply-avatar reply-avatar--sm" :class="'tone-' + avatarTone(child.authorName || child.id)">
                            <img v-if="child.authorAvatarUrl" class="avatar-img" :src="child.authorAvatarUrl" alt="" loading="lazy" />
                            <template v-else>{{ initialOf(child.authorName || '匿') }}</template>
                          </span>
                          <div class="reply-body">
                            <div class="reply-meta">
                              <a v-if="replyAuthorHref(child)" class="reply-author-link" :href="replyAuthorHref(child)"><strong>{{ child.authorName || '匿名同学' }}</strong></a>
                              <strong v-else>{{ child.authorName || '匿名同学' }}</strong>
                              <span v-if="child.isAnonymous" class="badge">匿名</span>
                              <span v-if="child.parentReplyId && Number(child.parentReplyId) !== Number(threadItem.root.id)" class="reply-parent-tag">{{ parentLabel(child) }}</span>
                              <span class="reply-time">· {{ timeAgo(child.createdAt) }}</span>
                            </div>
                            <p class="reply-content"><LinkText :text="child.content" /></p>
                            <div class="reply-actions">
                              <button class="text-btn" type="button" @click="startReply(child)">回复</button>
                              <button v-if="child.canDelete" class="text-btn reply-delete-btn" type="button" aria-label="删除评论" :disabled="replyDeletingId === child.id" @click="deleteReply(child)">{{ replyDeletingId === child.id ? '删除中…' : '删除' }}</button>
                            </div>
                          </div>
                        </div>
                      </div>
                      <button class="reply-collapse-btn" type="button" :aria-expanded="true" @click="toggleReplies(threadItem.root.id)">
                        <span>收起</span>
                        <UiIcon name="chevronDown" :size="14" />
                      </button>
                    </template>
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

          <div class="comment-dock" role="region" aria-label="发表评论">
              <div v-if="mentionOpen && mentionItems.length" class="mention-pop mention-pop--up" role="listbox" aria-label="选择要 @ 的同学">
                <button v-for="(u, i) in mentionItems" :key="u.id" type="button" class="mention-item" :class="{ active: i === mentionIndex }" role="option" :aria-selected="i === mentionIndex ? 'true' : 'false'" @mousedown.prevent @click="pickMention(u)">@{{ u.username }}</button>
              </div>
              <template v-if="session">
                <div v-if="replyParent" class="comment-dock-target">
                  <span>回复 <strong>{{ replyParent.authorName || '匿名同学' }}</strong></span>
                  <button class="text-btn" type="button" @click="cancelReply">取消</button>
                </div>
                <div class="comment-dock-row">
                  <input v-model="replyForm.content" class="comment-dock-input" type="text" maxlength="2000" placeholder="写下你的评论……（输入 @ 可以提及同学）" aria-label="评论内容" @input="onDockInput" @blur="onDockBlur" @keydown="onDockKeydown" />
                  <label class="comment-dock-anon">
                    <input v-model="replyForm.isAnonymous" type="checkbox" />
                    <span>匿名</span>
                  </label>
                  <button class="btn btn-primary comment-dock-send" type="button" :disabled="replySubmitting" @click="submitReply">
                    <span v-if="replySubmitting" class="spinner" aria-hidden="true"></span>
                    <span>{{ replySubmitting ? '发送中' : '发送' }}</span>
                  </button>
                </div>
                <p v-if="replyError" class="field-error comment-dock-error">{{ replyError }}</p>
              </template>
              <div v-else class="comment-dock-row comment-dock-guest">
                <span class="comment-dock-guest-text">登录后参与评论</span>
                <a class="btn btn-primary comment-dock-send" :href="loginHref">去登录</a>
              </div>
          </div>
        </template>
        </main>
        <RightSidebar />
      </div>
      <DeleteThreadModal :open="showDeleteThread" :thread="thread" @close="showDeleteThread = false" @deleted="handleThreadDeleted" />
    </div>
  `
};
