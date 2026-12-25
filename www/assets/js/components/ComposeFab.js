import { computed } from 'vue';
import { route } from '../core/router.js';

export default {
  name: 'ComposeFab',
  setup: function () {
    const hidden = computed(function () {
      // 发帖页也保留悬浮按钮：点击后进入发帖页时按钮不再消失；
      // 仅在登录页、帖子详情、私信/通知页隐藏，避免遮挡这些页面的输入区。
      return route.path === '/auth' || route.path.indexOf('/thread/') === 0 || route.path.indexOf('/messages') === 0 || route.path === '/notifications';
    });
    function onComposeClick() {
      // 已在发帖页时再次点击：回到表单顶部（仍保留按钮，避免“点了就消失”）。
      if (route.path === '/new') {
        const target = document.getElementById('compose-title') || document.querySelector('.compose-form');
        if (target && target.scrollIntoView) target.scrollIntoView({ block: 'start', behavior: 'smooth' });
      }
    }
    return { hidden: hidden, onComposeClick: onComposeClick };
  },
  template: `
    <a v-if="!hidden" class="compose-fab" href="#/new" aria-label="发帖" title="发帖" @click="onComposeClick">
      <UiIcon name="plus" :size="26" />
    </a>
  `
};
