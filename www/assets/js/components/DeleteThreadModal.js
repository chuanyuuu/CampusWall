import { ref, watch, onBeforeUnmount } from 'vue';
import { deleteThread } from '../services/threads.js';
import { showToast } from '../core/store.js';

export default {
  name: 'DeleteThreadModal',
  props: {
    open: { type: Boolean, default: false },
    thread: { type: Object, default: null }
  },
  emits: ['close', 'deleted'],
  setup: function (props, context) {
    const currentThread = ref(null);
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
      if (submitting.value || !currentThread.value) return;
      const target = currentThread.value;
      submitting.value = true;
      error.value = '';
      try {
        await deleteThread(target.id);
        showToast('帖子已删除', 'success');
        context.emit('deleted', target);
        context.emit('close');
      } catch (requestError) {
        error.value = (requestError && requestError.message) || '删除帖子失败，请稍后重试';
      } finally {
        submitting.value = false;
      }
    }

    watch(function () { return props.open; }, function (open) {
      if (open) {
        currentThread.value = props.thread || null;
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
      currentThread: currentThread,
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
          <section class="modal-panel modal-panel--confirm" role="dialog" aria-modal="true" aria-labelledby="delete-thread-title">
            <header class="modal-head">
              <div class="modal-head-main">
                <span class="modal-icon modal-icon--danger"><UiIcon name="trash" :size="20" /></span>
                <div>
                  <h2 id="delete-thread-title" class="modal-title">删除帖子</h2>
                  <p class="modal-sub">删除后该帖子将不再显示</p>
                </div>
              </div>
              <button class="icon-btn" type="button" aria-label="关闭" :disabled="submitting" @click="close">
                <UiIcon name="close" :size="18" />
              </button>
            </header>

            <div class="delete-forum-body">
              <p class="delete-forum-text">
                确定要删除帖子 <strong>「{{ currentThread ? currentThread.title : '' }}」</strong> 吗？
              </p>
              <div class="delete-forum-warning">
                <UiIcon name="alert" :size="16" />
                <span>帖子及其评论将一并隐藏/删除，操作不可恢复。</span>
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
