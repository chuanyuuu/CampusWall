export default {
  name: 'NotFound',
  props: { route: { type: Object, default: function () { return {}; } } },
  template: `
    <div class="page-shell">
      <div class="detail-column">
        <div class="state-card empty-state">
          <span class="state-icon"><UiIcon name="alert" :size="28" /></span>
          <h2 class="state-title">页面走丢了</h2>
          <p class="state-text">你访问的页面不存在，可能已经被移动或删除。</p>
          <a class="btn btn-primary" href="#/">回到论坛</a>
        </div>
      </div>
    </div>
  `
};
