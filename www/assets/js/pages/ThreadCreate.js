import { ref, reactive, computed, onMounted, onBeforeUnmount, nextTick } from 'vue';
import { appState, showToast } from '../core/store.js';
import { navigate } from '../core/router.js';
import { listForums } from '../services/forums.js';
import { createThread } from '../services/threads.js';
import { renderMarkdown } from '../core/markdown.js';
import { searchUsers } from '../services/user.js';
import { findMentionTrigger, insertMention } from '../core/mention.js';
import { uploadAttachment } from '../services/attachments.js';

export default {
  name: 'ThreadCreate',
  props: { route: { type: Object, default: function () { return {}; } } },
  setup: function (props) {
    const session = computed(function () { return appState.session; });
    const loggedIn = computed(function () {
      return !!(session.value && session.value.accessToken);
    });
    const forums = ref([]);
    const forumsLoading = ref(true);
    const forumsError = ref('');
    const form = reactive({
      forumId: 0,
      title: '',
      content: '',
      isAnonymous: false
    });
    const errors = reactive({
      forumId: '',
      title: '',
      content: '',
      general: ''
    });
    const submitting = ref(false);

    /* Markdown 编辑器 */
    const mdMode = ref('split');
    const mdCollapsed = ref(false);
    const mdTextarea = ref(null);
    const fileInput = ref(null);
    const localMedia = ref([]);
    const MAX_MEDIA = 4;
    const MAX_IMAGE_BYTES = 20 * 1024 * 1024;
    const MAX_VIDEO_BYTES = 100 * 1024 * 1024;
    const IMAGE_MIME_RE = /^image\/(jpeg|png|gif|webp)$/i;
    const VIDEO_MIME_RE = /^video\/(mp4|webm|quicktime)$/i;

    function mediaTypeOf(file) {
      let type = String((file && file.type) || '').toLowerCase();
      const name = String((file && file.name) || '').toLowerCase();
      if (type === 'image/jpg') type = 'image/jpeg';
      if (type === 'video/x-m4v' || type === 'video/m4v') type = 'video/mp4';
      // 手机浏览器/文件管理器的 MIME 可能为空，按扩展名兜底判断。
      if (!type || type === 'application/octet-stream') {
        if (/\.(jpe?g)$/.test(name)) type = 'image/jpeg';
        else if (/\.png$/.test(name)) type = 'image/png';
        else if (/\.gif$/.test(name)) type = 'image/gif';
        else if (/\.webp$/.test(name)) type = 'image/webp';
        else if (/\.(mp4|m4v)$/.test(name)) type = 'video/mp4';
        else if (/\.webm$/.test(name)) type = 'video/webm';
        else if (/\.mov$/.test(name)) type = 'video/quicktime';
      }
      return type;
    }

    function mediaKindOf(type) {
      if (IMAGE_MIME_RE.test(type)) return 'image';
      if (VIDEO_MIME_RE.test(type)) return 'video';
      return '';
    }

    const tagOptions = ['日常', '求助', '分享', '吐槽', '活动', '学习'];
    const selectedTags = ref([]);
    let mediaSeq = 0;
    const contentPreviewHtml = computed(function () {
      return renderMarkdown(form.content);
    });
    function toggleTag(tag) {
      const index = selectedTags.value.indexOf(tag);
      if (index >= 0) selectedTags.value.splice(index, 1);
      else if (selectedTags.value.length >= 4) showToast('最多选择 4 个标签', 'info');
      else selectedTags.value.push(tag);
    }
    function applyEdit(before, after, placeholder) {
      const el = mdTextarea.value;
      const value = form.content;
      const start = el ? el.selectionStart : value.length;
      const end = el ? el.selectionEnd : value.length;
      const selected = value.slice(start, end) || placeholder || '';
      const next = value.slice(0, start) + before + selected + after + value.slice(end);
      if (next.length > 20000) { showToast('正文不能超过 20000 字', 'error'); return; }
      form.content = next;
      nextTick(function () {
        if (!el) return;
        el.focus();
        const pos = start + before.length + selected.length;
        el.setSelectionRange(pos, pos);
      });
    }
    function prefixLine(prefix) {
      const el = mdTextarea.value;
      const value = form.content;
      const pos = el ? el.selectionStart : value.length;
      const lineStart = value.lastIndexOf('\n', pos - 1) + 1;
      const next = value.slice(0, lineStart) + prefix + value.slice(lineStart);
      if (next.length > 20000) return;
      form.content = next;
      nextTick(function () { if (!el) return; el.focus(); const p2 = pos + prefix.length; el.setSelectionRange(p2, p2); });
    }
    function pickMedia() {
      if (!loggedIn.value) { showToast('登录后才能上传图片或视频', 'info'); return; }
      if (localMedia.value.length >= MAX_MEDIA) { showToast('最多上传 4 个图片或视频', 'info'); return; }
      if (fileInput.value) { fileInput.value.value = ''; fileInput.value.click(); }
    }
    async function uploadPickedMedia(item, file) {
      try {
        const data = await uploadAttachment(file);
        if (!data || !data.attachmentId) throw new Error('服务器返回的数据不完整');
        item.attachmentId = Number(data.attachmentId);
        if (data.mime) {
          item.mime = String(data.mime).toLowerCase();
          const kind = mediaKindOf(item.mime);
          if (kind) item.kind = kind;
        }
        if (data.url) item.url = data.url;
        item.status = 'done';
        item.error = '';
      } catch (error) {
        item.status = 'failed';
        item.error = (error && error.message) || '上传失败';
        showToast(item.error, 'error');
      }
    }
    function onPickFiles(event) {
      const input = event.target;
      const files = Array.from((input && input.files) || []);
      if (input) input.value = '';
      if (!loggedIn.value) { showToast('登录后才能上传图片或视频', 'info'); return; }
      const remain = MAX_MEDIA - localMedia.value.length;
      if (remain <= 0) { showToast('最多上传 4 个图片或视频', 'info'); return; }
      const picked = files.slice(0, remain);
      picked.forEach(function (file) {
        const mime = mediaTypeOf(file);
        const kind = mediaKindOf(mime);
        if (!kind) { showToast('仅支持 JPG、PNG、GIF、WebP 图片或 MP4、WebM、MOV 视频', 'error'); return; }
        if (kind === 'image' && file.size > MAX_IMAGE_BYTES) { showToast('单张图片不能超过 20MB', 'error'); return; }
        if (kind === 'video' && file.size > MAX_VIDEO_BYTES) { showToast('单个视频不能超过 100MB', 'error'); return; }
        const previewUrl = URL.createObjectURL(file);
        localMedia.value.push({ id: ++mediaSeq, kind: kind, mime: mime, name: file.name, dataUrl: previewUrl, url: '', attachmentId: 0, status: 'uploading', error: '' });
        const item = localMedia.value[localMedia.value.length - 1];
        uploadPickedMedia(item, file);
      });
      if (files.length > remain) showToast('最多上传 4 个图片或视频，已保留前 ' + remain + ' 个', 'info');
    }
    function removeLocalMedia(id) {
      const target = localMedia.value.find(function (img) { return img.id === id; });
      if (target && target.dataUrl && String(target.dataUrl).startsWith('blob:')) URL.revokeObjectURL(target.dataUrl);
      localMedia.value = localMedia.value.filter(function (img) { return img.id !== id; });
    }
    function insertImageUrl() {
      const url = window.prompt('输入图片链接（https://...）');
      if (!url) return;
      const clean = url.trim();
      if (!/^(https?:\/\/|data:image\/)/i.test(clean)) { showToast('请输入 http(s) 图片链接', 'error'); return; }
      applyEdit('![图片](', ')', clean);
      const el = mdTextarea.value;
      if (el) nextTick(function () { el.focus(); });
    }
    const mdTools = [
      { id: 'heading', title: '标题', icon: 'heading', run: function () { prefixLine('## '); } },
      { id: 'bold', title: '粗体', icon: 'bold', run: function () { applyEdit('**', '**', '粗体文字'); } },
      { id: 'italic', title: '斜体', icon: 'italic', run: function () { applyEdit('*', '*', '斜体文字'); } },
      { id: 'quote', title: '引用', icon: 'quote', run: function () { prefixLine('> '); } },
      { id: 'code', title: '行内代码', icon: 'code', run: function () { applyEdit('`', '`', 'code'); } },
      { id: 'codeblock', title: '代码块', icon: 'external', run: function () { applyEdit('\n```\n', '\n```\n', '代码'); } },
      { id: 'list', title: '列表', icon: 'list', run: function () { prefixLine('- '); } },
      { id: 'link', title: '链接', icon: 'at', run: function () { applyEdit('[', '](https://)', '链接文字'); } }
    ];

    /* @ 提及：正文里输入 @ 弹出候选用户 */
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
    function onContentInput(event) {
      clearError('content');
      detectMention(event.target);
    }
    function onContentBlur() {
      window.setTimeout(function () { closeMention(); }, 160);
    }
    function pickContentMention(user) {
      if (!user) return;
      const el = document.getElementById('compose-content');
      const cursor = el ? el.selectionStart : form.content.length;
      const res = insertMention(form.content, mentionStart.value, cursor, user.username);
      form.content = res.text;
      closeMention();
      nextTick(function () {
        if (!el) return;
        el.focus();
        el.setSelectionRange(res.cursor, res.cursor);
      });
    }
    function onContentKeydown(event) {
      if (!mentionOpen.value || !mentionItems.value.length) return;
      if (event.key === 'ArrowDown') { event.preventDefault(); mentionIndex.value = (mentionIndex.value + 1) % mentionItems.value.length; }
      else if (event.key === 'ArrowUp') { event.preventDefault(); mentionIndex.value = (mentionIndex.value - 1 + mentionItems.value.length) % mentionItems.value.length; }
      else if (event.key === 'Enter' && !event.isComposing) { event.preventDefault(); pickContentMention(mentionItems.value[mentionIndex.value]); }
      else if (event.key === 'Escape') { event.preventDefault(); closeMention(); }
    }

    const userRole = computed(function () {
      return Number(session.value && session.value.user ? session.value.user.role : 0);
    });
    function canPostIn(forum) {
      return Number(userRole.value) >= Number((forum && forum.postRoleMin) || 0);
    }
    const restrictedForums = computed(function () {
      return forums.value.filter(function (forum) { return !canPostIn(forum); });
    });
    const restrictedHint = computed(function () {
      if (!restrictedForums.value.length) return '';
      const names = restrictedForums.value.map(function (forum) { return forum.name; }).join('、');
      return names + '仅管理员可发帖，请选择其他版块。';
    });

    const loginHref = computed(function () {
      const query = props.route.query || {};
      const preset = query.forumId ? '?forumId=' + encodeURIComponent(query.forumId) : '';
      return '#/auth?redirect=' + encodeURIComponent('/new' + preset);
    });

    function applyPreset() {
      const query = props.route.query || {};
      const wanted = query.forumId ? Number(query.forumId) : 0;
      const eligible = forums.value.filter(canPostIn);
      if (wanted && eligible.some(function (forum) { return Number(forum.id) === wanted; })) {
        form.forumId = wanted;
      } else if (!form.forumId || !eligible.some(function (forum) { return Number(forum.id) === Number(form.forumId); })) {
        form.forumId = eligible.length ? Number(eligible[0].id) : 0;
      }
    }

    async function loadForums() {
      forumsLoading.value = true;
      forumsError.value = '';
      try {
        forums.value = await listForums();
        applyPreset();
      } catch (requestError) {
        forumsError.value = (requestError && requestError.message) || '版块加载失败';
      } finally {
        forumsLoading.value = false;
      }
    }

    function clearError(field) {
      if (field === 'general') {
        errors.general = '';
        return;
      }
      errors[field] = '';
      if (errors.general) errors.general = '';
    }

    function validate() {
      errors.forumId = '';
      errors.title = '';
      errors.content = '';
      errors.general = '';

      const chosen = Number(form.forumId);
      const chosenForum = forums.value.find(function (forum) { return Number(forum.id) === chosen; });
      if (!chosen || !chosenForum) {
        errors.forumId = '请选择要发布的版块';
      } else if (!canPostIn(chosenForum)) {
        errors.forumId = '该版块仅管理员可发帖';
      }
      const title = form.title.trim();
      if (!title) errors.title = '请输入帖子标题';
      else if (title.length > 100) errors.title = '标题不能超过 100 个字';

      const content = form.content.trim();
      if (!content) errors.content = '请输入帖子正文';
      else if (content.length > 20000) errors.content = '正文不能超过 20000 个字';

      return !errors.forumId && !errors.title && !errors.content;
    }

    function showValidationFeedback() {
      const first = errors.forumId || errors.title || errors.content;
      if (!first) return;
      showToast(first, 'error');
      nextTick(function () {
        const target = document.querySelector('.compose-form .field-error');
        if (target && target.scrollIntoView) target.scrollIntoView({ block: 'center', behavior: 'smooth' });
      });
    }

    async function submit() {
      if (submitting.value) return;
      if (localMedia.value.some(function (img) { return img.status === 'uploading'; })) {
        showToast('文件正在上传，请等待上传完成后再发布', 'info');
        return;
      }
      if (localMedia.value.some(function (img) { return img.status === 'failed'; })) {
        showToast('有文件上传失败，请移除后重试', 'error');
        return;
      }
      if (!validate()) {
        showValidationFeedback();
        return;
      }

      submitting.value = true;
      try {
        let finalContent = form.content;
        if (selectedTags.value.length) {
          finalContent = finalContent.replace(/\s*$/, '') + '\n\n' + selectedTags.value.map(function (t) { return '#' + t; }).join(' ');
        }
        if (finalContent.length > 20000) { showToast('正文加上标签后超过 20000 字', 'error'); return; }
        const data = await createThread({
          forumId: Number(form.forumId),
          title: form.title.trim(),
          content: finalContent,
          isAnonymous: loggedIn.value ? !!form.isAnonymous : true,
          attachmentIds: localMedia.value.filter(function (img) { return img.status === 'done' && img.attachmentId > 0; }).map(function (img) { return img.attachmentId; })
        });
        if (!data || !data.threadId) throw new Error('服务器返回的数据不完整');
        showToast('发帖成功', 'success');
        navigate('/thread/' + data.threadId);
      } catch (requestError) {
        if (requestError && requestError.status === 401) {
          showToast('登录已过期，请重新登录', 'info');
          const preset = props.route.query && props.route.query.forumId
            ? '?forumId=' + encodeURIComponent(props.route.query.forumId) : '';
          navigate('/auth', { redirect: '/new' + preset });
        } else {
          errors.general = (requestError && requestError.message) || '发帖失败，请稍后重试';
          showToast(errors.general, 'error');
        }
      } finally {
        submitting.value = false;
      }
    }

    onMounted(loadForums);
    onBeforeUnmount(function () {
      localMedia.value.forEach(function (img) {
        if (img.dataUrl && String(img.dataUrl).startsWith('blob:')) URL.revokeObjectURL(img.dataUrl);
      });
    });

    return {
      session: session,
      loggedIn: loggedIn,
      forums: forums,
      forumsLoading: forumsLoading,
      forumsError: forumsError,
      form: form,
      errors: errors,
      submitting: submitting,
      loginHref: loginHref,
      loadForums: loadForums,
      clearError: clearError,
      canPostIn: canPostIn,
      restrictedHint: restrictedHint,
      submit: submit,
      mentionOpen: mentionOpen,
      mentionItems: mentionItems,
      mentionIndex: mentionIndex,
      onContentInput: onContentInput,
      onContentBlur: onContentBlur,
      onContentKeydown: onContentKeydown,
      mdMode: mdMode,
      mdCollapsed: mdCollapsed,
      mdTextarea: mdTextarea,
      fileInput: fileInput,
      localMedia: localMedia,
      tagOptions: tagOptions,
      selectedTags: selectedTags,
      contentPreviewHtml: contentPreviewHtml,
      toggleTag: toggleTag,
      pickMedia: pickMedia,
      onPickFiles: onPickFiles,
      removeLocalMedia: removeLocalMedia,
      insertImageUrl: insertImageUrl,
      mdTools: mdTools,
      pickContentMention: pickContentMention
    };
  },
  template: `
    <div class="page-shell">
      <div class="layout">
        <SideBar />
        <main class="center-column">
        <div class="detail-topbar">
          <a class="ghost-btn" href="#/"><UiIcon name="back" :size="18" /><span>返回论坛</span></a>
          <span class="muted-label">{{ loggedIn ? '发布新帖' : '游客发帖' }}</span>
        </div>

          <section class="page-heading">
            <h1 class="page-heading-title">{{ loggedIn ? '发布新帖' : '游客发帖' }}</h1>
            <p class="page-heading-sub">{{ loggedIn ? '分享你的校园见闻和想法' : '无需登录即可发帖，游客帖子会自动匿名发布' }}</p>
          </section>

          <section class="compose-card">
            <div v-if="forumsLoading" class="state-card">
              <span class="state-icon"><UiIcon name="clock" :size="28" /></span>
              <p class="state-title">正在加载版块…</p>
            </div>

            <div v-else-if="forumsError" class="state-card error-state">
              <span class="state-icon"><UiIcon name="alert" :size="28" /></span>
              <h3 class="state-title">版块加载失败</h3>
              <p class="state-text">{{ forumsError }}</p>
              <button class="btn btn-primary" type="button" @click="loadForums">重新加载</button>
            </div>

            <div v-else-if="!forums.length" class="state-card empty-state">
              <span class="state-icon"><UiIcon name="grid" :size="28" /></span>
              <h3 class="state-title">暂时没有可用版块</h3>
              <p class="state-text">请联系管理员创建版块后再来发帖。</p>
            </div>

            <form v-else class="compose-form" novalidate @submit.prevent="submit">
              <transition name="alert">
                <div v-if="errors.general" class="form-alert" role="alert">
                  <UiIcon name="alert" :size="18" />
                  <span>{{ errors.general }}</span>
                </div>
              </transition>

              <div v-if="!loggedIn" class="compose-guest-note">
                <span class="compose-guest-icon"><UiIcon name="sparkles" :size="16" /></span>
                <span>
                  游客可以直接发帖，帖子会自动匿名发布；点赞、收藏和评论需要登录后再操作。
                  <a :href="loginHref">去登录</a>
                </span>
              </div>

              <div class="form-field" :class="{ hasError: errors.forumId }">
                <label for="compose-forum">版块</label>
                <select id="compose-forum" v-model="form.forumId" class="select" @change="clearError('forumId')">
                  <option :value="0" disabled>请选择版块</option>
                  <option v-for="forum in forums" :key="forum.id" :value="Number(forum.id)" :disabled="!canPostIn(forum)">
                    {{ forum.name }}{{ canPostIn(forum) ? '' : '（仅管理员）' }}
                  </option>
                </select>
                <p v-if="restrictedHint" class="form-hint compose-hint">
                  <UiIcon name="lock" :size="14" />
                  <span>{{ restrictedHint }}</span>
                </p>
                <transition name="field-error"><p v-if="errors.forumId" class="field-error">{{ errors.forumId }}</p></transition>
              </div>

              <div class="form-field" :class="{ hasError: errors.title }">
                <div class="field-label-row">
                  <label for="compose-title">标题</label>
                  <span class="char-counter">{{ form.title.length }}/100</span>
                </div>
                <input id="compose-title" v-model="form.title" class="input input--plain" type="text" maxlength="100" placeholder="一句话说清楚你想分享什么" autocomplete="off" @input="clearError('title')" />
                <transition name="field-error"><p v-if="errors.title" class="field-error">{{ errors.title }}</p></transition>
              </div>

              <div class="form-field" :class="{ hasError: errors.content }">
                <div class="field-label-row">
                  <label for="compose-content">正文 · 支持 Markdown</label>
                  <span class="char-counter">{{ form.content.length }}/20000</span>
                </div>
                <div class="mention-wrap">
                  <div class="md-editor">
                    <div class="md-toolbar">
                      <button v-for="tool in mdTools" :key="tool.id" class="md-tool" type="button" :title="tool.title" :aria-label="tool.title" @click="tool.run()"><UiIcon :name="tool.icon" :size="16" /></button>
                      <button class="md-tool" type="button" title="插入图片链接" aria-label="插入图片链接" @click="insertImageUrl"><UiIcon name="image" :size="16" /></button>
                      <button class="md-tool" type="button" title="上传图片或视频" aria-label="上传图片或视频" :disabled="!loggedIn" @click="pickMedia"><UiIcon name="upload" :size="16" /></button>
                      <span class="md-toolbar-spacer"></span>
                      <div class="md-mode" role="tablist" aria-label="编辑模式">
                        <button type="button" role="tab" :aria-selected="mdMode === 'edit' ? 'true' : 'false'" :class="{ active: mdMode === 'edit' }" @click="mdMode = 'edit'">编辑</button>
                        <button type="button" role="tab" :aria-selected="mdMode === 'split' ? 'true' : 'false'" :class="{ active: mdMode === 'split' }" @click="mdMode = 'split'">分栏</button>
                        <button type="button" role="tab" :aria-selected="mdMode === 'preview' ? 'true' : 'false'" :class="{ active: mdMode === 'preview' }" @click="mdMode = 'preview'">预览</button>
                      </div>
                    </div>
                    <div class="md-body" :class="{ split: mdMode === 'split' }" v-show="!mdCollapsed">
                      <textarea v-show="mdMode !== 'preview'" id="compose-content" ref="mdTextarea" v-model="form.content" rows="9" maxlength="20000" placeholder="写下你想说的内容……支持 Markdown，输入 @ 可以提及同学" @input="onContentInput" @blur="onContentBlur" @keydown="onContentKeydown"></textarea>
                      <div v-show="mdMode !== 'edit'" class="md-preview">
                        <template v-if="form.content.trim()"><div v-html="contentPreviewHtml"></div></template>
                        <p v-else class="md-empty">实时预览会显示在这里…</p>
                        <div v-if="localMedia.length" class="img-preview-row">
                          <div v-for="media in localMedia" :key="media.id" class="img-preview-item" :class="{ 'is-video': media.kind === 'video' }">
                            <video v-if="media.kind === 'video'" :src="media.dataUrl" muted playsinline preload="metadata"></video>
                            <img v-else :src="media.dataUrl" :alt="media.name" />
                            <span v-if="media.kind === 'video'" class="media-kind-badge">视频</span>
                          </div>
                        </div>
                      </div>
                    </div>
                    <button class="md-collapse-toggle" type="button" @click="mdCollapsed = !mdCollapsed"><UiIcon :name="mdCollapsed ? 'chevronDown' : 'chevronUp'" :size="14" /><span>{{ mdCollapsed ? '展开编辑器' : '收起编辑器' }}</span></button>
                  </div>
                  <div class="compose-image-bar">
                    <div class="compose-media-input-wrap">
                      <button class="ghost-btn compose-image-btn" type="button" :disabled="!loggedIn || localMedia.length >= 4" @click="pickMedia"><UiIcon name="upload" :size="16" /><span>上传图片/视频</span></button>
                      <input ref="fileInput" id="compose-media-input" type="file" accept="image/*,video/*" multiple class="compose-media-input" aria-label="选择图片或视频" title="选择图片或视频" :disabled="!loggedIn || localMedia.length >= 4" @change="onPickFiles" />
                    </div>
                    <span class="form-hint">{{ loggedIn ? '图片：JPG、PNG、GIF、WebP，≤20MB；视频：MP4、WebM、MOV，≤100MB；最多 4 个' : '登录后可以上传图片或视频' }}</span>
                  </div>
                  <div v-if="localMedia.length" class="img-preview-row">
                    <div v-for="media in localMedia" :key="'l' + media.id" class="img-preview-item" :class="{ 'is-video': media.kind === 'video', 'is-uploading': media.status === 'uploading', 'is-failed': media.status === 'failed' }">
                      <video v-if="media.kind === 'video'" :src="media.dataUrl" muted playsinline preload="metadata"></video>
                      <img v-else :src="media.dataUrl" :alt="media.name" />
                      <span v-if="media.kind === 'video'" class="media-kind-badge">视频</span>
                      <span v-if="media.status === 'uploading'" class="img-upload-state">上传中…</span>
                      <span v-else-if="media.status === 'failed'" class="img-upload-state img-upload-state--error">上传失败</span>
                      <button type="button" aria-label="移除附件" @click="removeLocalMedia(media.id)">✕</button>
                    </div>
                  </div>
                  <p v-if="localMedia.length" class="form-hint">图片/视频上传完成后会随帖子一起发布。</p>
                  <div v-if="mentionOpen && mentionItems.length" class="mention-pop mention-pop--down" role="listbox" aria-label="选择要 @ 的同学">
                    <button v-for="(u, i) in mentionItems" :key="u.id" type="button" class="mention-item" :class="{ active: i === mentionIndex }" role="option" :aria-selected="i === mentionIndex ? 'true' : 'false'" @mousedown.prevent @click="pickContentMention(u)">@{{ u.username }}</button>
                  </div>
                </div>
                <transition name="field-error"><p v-if="errors.content" class="field-error">{{ errors.content }}</p></transition>
              </div>

              <div class="form-field">
                <div class="field-label-row">
                  <label>标签</label>
                  <span class="char-counter">{{ selectedTags.length }}/4</span>
                </div>
                <div class="tag-picker">
                  <button v-for="tag in tagOptions" :key="tag" type="button" class="tag-chip" :class="{ active: selectedTags.indexOf(tag) >= 0 }" @click="toggleTag(tag)">#{{ tag }}</button>
                </div>
                <p class="form-hint">选中的标签会以 #标签 形式附在正文末尾，发帖后显示为标签。</p>
              </div>

              <label v-if="loggedIn" class="remember-row">
                <input v-model="form.isAnonymous" type="checkbox" />
                <span class="checkbox-ui" aria-hidden="true"></span>
                <span>匿名发布（其他同学看不到你的用户名）</span>
              </label>
              <p v-else class="form-hint compose-hint">
                <UiIcon name="lock" :size="14" />
                <span>游客帖子默认匿名发布，其他同学看不到你的身份。</span>
              </p>

              <div class="compose-actions">
                <a class="ghost-btn" href="#/">取消</a>
                <button class="btn btn-primary" type="submit" :disabled="submitting">
                  <span v-if="submitting" class="spinner" aria-hidden="true"></span>
                  <UiIcon v-else name="send" :size="16" />
                  <span>{{ submitting ? '发布中...' : (loggedIn ? '发布帖子' : '游客发帖') }}</span>
                </button>
              </div>
            </form>
          </section>
        </main>
        <RightSidebar />
      </div>
    </div>
  `
};
