import { ref, watch, onMounted, onBeforeUnmount } from 'vue';

/**
 * 列表底部的触底探测器。
 * 当哨兵元素进入视口底部附近、还有更多数据且当前未在加载时，
 * 触发一次 intersect 事件，由页面负责调用下一页接口。
 */
export default {
  name: 'InfiniteScroll',
  props: {
    hasMore: { type: Boolean, default: false },
    loading: { type: Boolean, default: false },
    distance: { type: Number, default: 360 }
  },
  emits: ['intersect'],
  setup: function (props, context) {
    const el = ref(null);
    let attached = false;

    function inRange() {
      if (!el.value) return false;
      const rect = el.value.getBoundingClientRect();
      const viewport = window.innerHeight || document.documentElement.clientHeight || 0;
      return rect.top <= viewport + props.distance;
    }

    function check() {
      if (!props.hasMore || props.loading) return;
      if (inRange()) context.emit('intersect');
    }

    function attach() {
      if (attached) return;
      attached = true;
      window.addEventListener('scroll', check, { passive: true });
      window.addEventListener('resize', check);
      window.addEventListener('touchmove', check, { passive: true });
    }

    function detach() {
      if (!attached) return;
      attached = false;
      window.removeEventListener('scroll', check);
      window.removeEventListener('resize', check);
      window.removeEventListener('touchmove', check);
    }

    onMounted(function () {
      attach();
      check();
    });
    onBeforeUnmount(detach);

    watch(function () { return [props.hasMore, props.loading]; }, function () {
      check();
    });

    return { el: el };
  },
  template: '<div ref="el" class="infinite-sentinel" aria-hidden="true"></div>'
};
