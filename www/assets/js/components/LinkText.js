import { computed } from 'vue';
import { splitLinks } from '../core/linkify.js';
import { splitMentions } from '../core/mention.js';
import { searchUsers } from '../services/user.js';
import { navigate } from '../core/router.js';
import { showToast } from '../core/store.js';

export default {
  name: 'LinkText',
  props: { text: { type: String, default: '' } },
  setup: function (props) {
    const parts = computed(function () {
      const out = [];
      splitLinks(props.text).forEach(function (part) {
        if (part.type === 'link') { out.push(part); return; }
        splitMentions(part.text).forEach(function (sub) { out.push(sub); });
      });
      return out;
    });
    async function openMention(name) {
      try {
        const users = await searchUsers(name);
        const exact = (users || []).find(function (u) {
          return String(u.username).toLowerCase() === String(name).toLowerCase();
        });
        if (exact) { navigate('/user/' + exact.id); return; }
      } catch (error) { /* ignore */ }
      showToast('没有找到用户 @' + name, 'info');
    }
    return { parts: parts, openMention: openMention };
  },
  template: `<span class="link-text"><template v-for="(p, i) in parts" :key="i"><a v-if="p.type === 'link'" class="linkified" :href="p.href" target="_blank" rel="noopener noreferrer">{{ p.text }}</a><button v-else-if="p.type === 'mention'" class="mention" type="button" @click="openMention(p.name)">{{ p.text }}</button><template v-else>{{ p.text }}</template></template></span>`
};
