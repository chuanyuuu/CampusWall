import { reactive, ref, watch, onBeforeUnmount } from 'vue';
import { createForum } from '../services/forums.js';
import { showToast } from '../core/store.js';

export default {
  name: 'CreateForumModal',
  props: {
    open: { type: Boolean, default: false }
  },
  emits: ['close', 'created'],
  setup: function (props, context) {
    const form = reactive({
      name: '',
      description: '',
      adminOnly: false
    });
    const errors = reactive({
      name: '',
      general: ''
    });
    const submitting = ref(false);
    const nameInput = ref(null);

    function resetForm() {
      form.name = '';
      form.description = '';
      form.adminOnly = false;
      errors.name = '';
      errors.general = '';
      submitting.value = false;
    }

    function clearError() {
      errors.general = '';
      if (errors.name) errors.name = '';
    }

    function close() {
      if (submitting.value) return;
      context.emit('close');
    }

    function onKeydown(event) {
      if (event.key === 'Escape' && props.open) close();
    }

    function validate() {
      errors.name = '';
      errors.general = '';
      const name = form.name.trim();
      const desc = form.description.trim();
      if (!name) errors.name = '请输入板块名称';
      else if (name.length > 50) errors.name = '板块名称不能超过 50 个字';
      if (!errors.name && desc.length > 200) errors.general = '板块简介不能超过 200 个字';
      return !errors.name && !errors.general;
    }

    async function submit() {
      if (submitting.value || !validate()) return;
      submitting.value = true;
      try {
        const data = await createForum({
          name: form.name.trim(),
          description: form.description.trim(),
          postRoleMin: form.adminOnly ? 2 : 0
        });
        if (!data || !data.forumId) throw new Error('服务器返回的数据不完整');
        showToast('板块创建成功', 'success');
        context.emit('created', data);
        context.emit('close');
      } catch (error) {
        errors.general = (error && error.message) || '创建板块失败，请稍后重试';
      } finally {
        submitting.value = false;
      }
    }

    watch(function () { return props.open; }, function (open) {
      if (open) {
        resetForm();
        document.body.style.overflow = 'hidden';
        document.addEventListener('keydown', onKeydown);
        window.requestAnimationFrame(function () {
          if (nameInput.value) nameInput.value.focus();
        });
      } else {
        document.body.style.overflow = '';
        document.removeEventListener('keydown', onKeydown);
      }
    }, { immediate: true });

    onBeforeUnmount(function () {
      document.removeEventListener('keydown', onKeydown);
      if (props.open) document.body.style.overflow = '';
    });

    return {
      form: form,
      errors: errors,
      submitting: submitting,
      nameInput: nameInput,
      clearError: clearError,
      close: close,
      submit: submit
    };
  },
  template: `
    <Teleport to="body">
      <Transition name="modal">
        <div v-if="open" class="modal-layer" @mousedown.self="close">
          <section class="modal-panel" role="dialog" aria-modal="true" aria-labelledby="create-forum-title">
            <header class="modal-head">
              <div class="modal-head-main">
                <span class="modal-icon"><UiIcon name="grid" :size="20" /></span>
                <div>
                  <h2 id="create-forum-title" class="modal-title">创建新板块</h2>
                  <p class="modal-sub">为同学们开辟一个全新的讨论空间</p>
                </div>
              </div>
              <button class="icon-btn" type="button" aria-label="关闭" :disabled="submitting" @click="close">
                <UiIcon name="close" :size="18" />
              </button>
            </header>

            <form class="modal-form" novalidate @submit.prevent="submit">
              <transition name="alert">
                <div v-if="errors.general" class="form-alert" role="alert">
                  <UiIcon name="alert" :size="18" />
                  <span>{{ errors.general }}</span>
                </div>
              </transition>

              <div class="form-field" :class="{ hasError: errors.name }">
                <div class="field-label-row">
                  <label for="new-forum-name">板块名称</label>
                  <span class="char-counter">{{ form.name.length }}/50</span>
                </div>
                <input id="new-forum-name" ref="nameInput" v-model="form.name" class="input input--plain" type="text" maxlength="50" placeholder="例如：校园活动" autocomplete="off" @input="clearError" />
                <transition name="field-error"><p v-if="errors.name" class="field-error">{{ errors.name }}</p></transition>
              </div>

              <div class="form-field">
                <div class="field-label-row">
                  <label for="new-forum-desc">板块简介</label>
                  <span class="char-counter">{{ form.description.length }}/200</span>
                </div>
                <textarea id="new-forum-desc" v-model="form.description" class="textarea modal-textarea" rows="3" maxlength="200" placeholder="简单介绍一下这个板块，让同学们知道这里聊些什么" @input="clearError"></textarea>
              </div>

              <div class="modal-permission">
                <label class="remember-row">
                  <input v-model="form.adminOnly" type="checkbox" />
                  <span class="checkbox-ui" aria-hidden="true"></span>
                  <span>仅管理员可发帖</span>
                </label>
                <p class="form-hint modal-hint">
                  <UiIcon name="lock" :size="14" />
                  <span>开启后普通同学只能浏览该版块；关闭后所有已登录用户和游客都可以发帖。</span>
                </p>
              </div>

              <div class="modal-actions">
                <button class="ghost-btn" type="button" :disabled="submitting" @click="close">取消</button>
                <button class="btn btn-primary" type="submit" :disabled="submitting">
                  <span v-if="submitting" class="spinner" aria-hidden="true"></span>
                  <UiIcon v-else name="plus" :size="16" />
                  <span>{{ submitting ? '创建中...' : '创建板块' }}</span>
                </button>
              </div>
            </form>
          </section>
        </div>
      </Transition>
    </Teleport>
  `
};
