import { ref, reactive, computed, onMounted, nextTick } from 'vue';
import { appState, showToast } from '../core/store.js';
import { navigate } from '../core/router.js';
import { listForums } from '../services/forums.js';
import { createThread } from '../services/threads.js';
import { searchUsers } from '../services/user.js';
import { findMentionTrigger, insertMention } from '../core/mention.js';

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

    async function submit() {
      if (submitting.value) return;
      if (!validate()) return;

      submitting.value = true;
      try {
        const data = await createThread({
          forumId: Number(form.forumId),
          title: form.title.trim(),
          content: form.content,
          isAnonymous: loggedIn.value ? !!form.isAnonymous : true,
          attachmentIds: []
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
        }
      } finally {
        submitting.value = false;
      }
    }

    onMounted(loadForums);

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
                  <label for="compose-content">正文</label>
                  <span class="char-counter">{{ form.content.length }}/20000</span>
                </div>
                <div class="mention-wrap">
                  <textarea id="compose-content" v-model="form.content" class="textarea" rows="10" maxlength="20000" placeholder="写下你想说的内容……（输入 @ 可以提及同学）" @input="onContentInput" @blur="onContentBlur" @keydown="onContentKeydown"></textarea>
                  <div v-if="mentionOpen && mentionItems.length" class="mention-pop mention-pop--down" role="listbox" aria-label="选择要 @ 的同学">
                    <button v-for="(u, i) in mentionItems" :key="u.id" type="button" class="mention-item" :class="{ active: i === mentionIndex }" role="option" :aria-selected="i === mentionIndex ? 'true' : 'false'" @mousedown.prevent @click="pickContentMention(u)">@{{ u.username }}</button>
                  </div>
                </div>
                <transition name="field-error"><p v-if="errors.content" class="field-error">{{ errors.content }}</p></transition>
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
