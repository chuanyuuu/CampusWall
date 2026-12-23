import { computed } from 'vue';
import { route } from '../core/router.js';

export default {
  name: 'ComposeFab',
  setup: function () {
    const hidden = computed(function () {
      return route.path === '/new' || route.path === '/auth' || route.path.indexOf('/thread/') === 0 || route.path.indexOf('/messages') === 0 || route.path === '/notifications';
    });
    return { hidden: hidden };
  },
  template: `
    <a v-if="!hidden" class="compose-fab" href="#/new" aria-label="发帖" title="发帖">
      <UiIcon name="plus" :size="26" />
    </a>
  `
};
