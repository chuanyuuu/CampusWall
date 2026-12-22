import { ref, computed, watch } from 'vue';
import { getLinkPreview } from '../services/preview.js';
import { hostOf } from '../core/linkify.js';

export default {
  name: 'LinkPreview',
  props: { url: { type: String, required: true } },
  setup: function (props) {
    const preview = ref(null);
    const imgFailed = ref(false);
    const host = computed(function () { return hostOf(props.url); });

    async function load() {
      preview.value = null;
      imgFailed.value = false;
      if (!props.url) return;
      try {
        const data = await getLinkPreview(props.url);
        if (data && (data.title || data.image || data.description)) preview.value = data;
      } catch (error) {
        preview.value = null;
      }
    }

    watch(function () { return props.url; }, load, { immediate: true });

    return { preview: preview, imgFailed: imgFailed, host: host };
  },
  template: `<a v-if="preview" class="link-preview" :href="preview.url || url" target="_blank" rel="noopener noreferrer">
      <span class="link-preview-main">
        <strong class="link-preview-title">{{ preview.title || preview.url || url }}</strong>
        <span v-if="preview.description" class="link-preview-desc">{{ preview.description }}</span>
        <span class="link-preview-site">{{ preview.site || host }}</span>
      </span>
      <span v-if="preview.image && !imgFailed" class="link-preview-thumb">
        <img :src="preview.image" alt="" loading="lazy" @error="imgFailed = true" />
      </span>
    </a>`
};
