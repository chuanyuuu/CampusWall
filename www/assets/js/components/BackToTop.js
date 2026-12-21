import { ref, onMounted, onBeforeUnmount } from 'vue';

export default {
  name: 'BackToTop',
  setup: function () {
    const visible = ref(false);
    let raf = 0;
    function onScroll() {
      if (raf) return;
      raf = window.requestAnimationFrame(function () {
        raf = 0;
        visible.value = window.scrollY > 480;
      });
    }
    function toTop() {
      window.scrollTo({ top: 0, behavior: 'smooth' });
    }
    onMounted(function () {
      onScroll();
      window.addEventListener('scroll', onScroll, { passive: true });
    });
    onBeforeUnmount(function () {
      window.removeEventListener('scroll', onScroll);
      if (raf) window.cancelAnimationFrame(raf);
    });
    return { visible: visible, toTop: toTop };
  },
  template: `
    <transition name="btt">
      <button v-if="visible" class="back-to-top" type="button" aria-label="回到顶部" title="回到顶部" @click="toTop">
        <UiIcon name="chevronDown" :size="20" />
      </button>
    </transition>
  `
};
