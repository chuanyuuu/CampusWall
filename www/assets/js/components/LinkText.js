import { computed } from 'vue';
import { splitLinks } from '../core/linkify.js';

export default {
  name: 'LinkText',
  props: { text: { type: String, default: '' } },
  setup: function (props) {
    const parts = computed(function () { return splitLinks(props.text); });
    return { parts: parts };
  },
  template: `<span class="link-text"><template v-for="(p, i) in parts" :key="i"><a v-if="p.type === 'link'" class="linkified" :href="p.href" target="_blank" rel="noopener noreferrer">{{ p.text }}</a><template v-else>{{ p.text }}</template></template></span>`
};
