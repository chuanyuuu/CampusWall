import { appState } from '../core/store.js';

export default {
  name: 'ToastStack',
  setup: function () {
    return { appState: appState };
  },
  template: `
    <div class="toast-stack" aria-live="polite">
      <transition-group name="toast">
        <div v-for="toast in appState.toasts" :key="toast.id" class="toast" :class="'toast--' + toast.type">
          <UiIcon :name="toast.type === 'success' ? 'check' : (toast.type === 'error' ? 'alert' : 'sparkles')" :size="18" />
          <span>{{ toast.message }}</span>
        </div>
      </transition-group>
    </div>
  `
};
