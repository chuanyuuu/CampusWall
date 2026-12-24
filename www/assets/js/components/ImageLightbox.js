import { ref, nextTick, onMounted, onBeforeUnmount } from 'vue';
import { prefersReducedMotion } from '../core/fx.js';

export default {
  name: 'ImageLightbox',
  setup: function () {
    const open = ref(false);
    const src = ref('');
    const alt = ref('');
    const imgEl = ref(null);
    let fromRect = null;
    let closing = false;

    function animateIn() {
      const img = imgEl.value;
      if (!img || !fromRect || prefersReducedMotion() || !img.animate) return;
      const to = img.getBoundingClientRect();
      if (!to.width || !to.height) return;
      const scale = Math.max(0.18, Math.min(fromRect.width / to.width, fromRect.height / to.height));
      const dx = (fromRect.left + fromRect.width / 2) - (to.left + to.width / 2);
      const dy = (fromRect.top + fromRect.height / 2) - (to.top + to.height / 2);
      img.animate([
        { transform: 'translate(' + dx + 'px, ' + dy + 'px) scale(' + scale + ')', borderRadius: '12px', opacity: 0.7 },
        { transform: 'none', borderRadius: '14px', opacity: 1 }
      ], { duration: 340, easing: 'cubic-bezier(.2,.8,.2,1)' });
    }

    function onOpen(event) {
      src.value = event.detail.src;
      alt.value = event.detail.alt || '';
      fromRect = event.detail.rect || null;
      closing = false;
      open.value = true;
      document.documentElement.style.overflow = 'hidden';
      nextTick(function () { window.requestAnimationFrame(animateIn); });
    }
    function close() {
      if (closing) return;
      closing = true;
      const img = imgEl.value;
      document.documentElement.style.overflow = '';
      if (img && fromRect && !prefersReducedMotion() && img.animate) {
        const to = img.getBoundingClientRect();
        const scale = Math.max(0.18, Math.min(fromRect.width / to.width, fromRect.height / to.height));
        const dx = (fromRect.left + fromRect.width / 2) - (to.left + to.width / 2);
        const dy = (fromRect.top + fromRect.height / 2) - (to.top + to.height / 2);
        const anim = img.animate([
          { transform: 'none' },
          { transform: 'translate(' + dx + 'px, ' + dy + 'px) scale(' + scale + ')', opacity: 0.5 }
        ], { duration: 220, easing: 'cubic-bezier(.4,0,.6,1)' });
        anim.onfinish = function () { open.value = false; closing = false; };
      } else {
        open.value = false;
        closing = false;
      }
    }
    function onKey(event) { if (event.key === 'Escape' && open.value) close(); }

    onMounted(function () {
      window.addEventListener('cw:lightbox', onOpen);
      document.addEventListener('keydown', onKey);
    });
    onBeforeUnmount(function () {
      window.removeEventListener('cw:lightbox', onOpen);
      document.removeEventListener('keydown', onKey);
      document.documentElement.style.overflow = '';
    });

    return { open: open, src: src, alt: alt, imgEl: imgEl, close: close };
  },
  template: `
    <transition name="lightbox">
      <div v-if="open" class="lightbox-backdrop" role="dialog" aria-modal="true" aria-label="图片预览" @click.self="close">
        <button class="lightbox-close" type="button" aria-label="关闭预览" @click="close"><UiIcon name="close" :size="18" /></button>
        <img ref="imgEl" class="lightbox-img" :src="src" :alt="alt" @click="close" />
      </div>
    </transition>
  `
};
