import { ref, watch, onBeforeUnmount } from 'vue';
import { deleteForum } from '../services/forums.js';
import { showToast } from '../core/store.js';

export default {
  name: 'DeleteForumModal',
  props: {
    open: { type: Boolean, default: false },
    forum: { type: Object, default: null }
  },
  emits: ['close', 'deleted'],
  setup: function (props, context) {
    const currentForum = ref(null);
    const error = ref('');
    const submitting = ref(false);

    function close() {
      if (submitting.value) return;
      context.emit('close');
    }

    function onKeydown(event) {
      if (event.key === 'Escape' && props.open) close();
    }

    async function confirm() {
      if (submitting.value || !currentForum.value) return;
      const target = currentForum.value;
      submitting.value = true;
      error.value = '';
      try {
        await deleteForum(target.id);
        showToast('板块已删除', 'success');
        context.emit('deleted', target);
        context.emit('close');
      } catch (requestError) {
        error.value = (requestError && requestError.message) || '删除板块失败，请稍后重试';
      } finally {
        submitting.value = false;
      }
    }

    watch(function () { return props.open; }, function (open) {
      if (open) {
        currentForum.value = props.forum || null;
        error.value = '';
        submitting.value = false;
        document.body.style.overflow = 'hidden';
        document.addEventListener('keydown', onKeydown);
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
      currentForum: currentForum,
      error: error,
      submitting: submitting,
      close: close,
      confirm: confirm
    };
  },
  template: `
    <Teleport to="body">
      <Transition name="modal">
        <div v-if="open" class="modal-layer" @mousedown.self="close">
          <section class="modal-panel modal-panel--confirm" role="dialog" aria-modal="true" aria-labelledby="delete-forum-title">
            <header class="modal-head">
              <div class="modal-head-main">
                <span class="modal-icon modal-icon--danger"><UiIcon name="trash" :size="20" /></span>
                <div>
                  <h2 id="delete-forum-title" class="modal-title">删除板块</h2>
                  <p class="modal-sub">删除后该板块将不再显示</p>
                </div>
              </div>
              <button class="icon-btn" type="button" aria-label="关闭" :disabled="submitting" @click="close">
                <UiIcon name="close" :size="18" />
              </button>
            </header>

            <div class="delete-forum-body">
              <p class="delete-forum-text">
                确定要删除板块 <strong>「{{ currentForum ? currentForum.name : '' }}」</strong> 吗？
              </p>
              <div class="delete-forum-warning">
                <UiIcon name="alert" :size="16" />
                <span>板块中的帖子和评论会一并隐藏/删除，操作不可恢复。</span>
              </div>
              <transition name="alert">
                <div v-if="error" class="form-alert" role="alert">
                  <UiIcon name="alert" :size="18" />
                  <span>{{ error }}</span>
                </div>
              </transition>
            </div>

            <div class="modal-actions">
              <button class="ghost-btn" type="button" :disabled="submitting" @click="close">取消</button>
              <button class="btn btn-danger" type="button" :disabled="submitting" @click="confirm">
                <span v-if="submitting" class="spinner" aria-hidden="true"></span>
                <UiIcon v-else name="trash" :size="16" />
                <span>{{ submitting ? '删除中...' : '确认删除' }}</span>
              </button>
            </div>
          </section>
        </div>
      </Transition>
    </Teleport>
  `
};
