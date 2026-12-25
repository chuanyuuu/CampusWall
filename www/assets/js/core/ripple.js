/**
 * 按钮点击波纹：全局监听 pointerdown，在按钮内生成一圈扩散的水波（类似 Material ripple）
 */
const RIPPLE_SELECTOR = [
  '.btn', '.ghost-btn', '.ghost-pill', '.icon-btn', '.theme-toggle', '.link-btn',
  '.follow-btn', '.topbar-icon-btn', '.back-to-top', '.compose-fab', '.user-chip',
  '.feed-tab', '.tab-link', '.search-tab', '.x-nav-item', '.bottom-nav-item',
  '.dropdown-item', '.share-item', '.mention-item', '.comment-dock-send',
  '.chat-composer .btn', '.share-tab'
].join(', ');

export function initButtonRipple() {
  if (window.__cwRippleBound) return;
  window.__cwRippleBound = true;

  document.addEventListener('pointerdown', function (event) {
    if (event.button !== undefined && event.button > 0) return;
    const target = event.target && event.target.closest ? event.target.closest(RIPPLE_SELECTOR) : null;
    if (!target || target.disabled) return;
    if (target.getAttribute('aria-disabled') === 'true') return;
    const rect = target.getBoundingClientRect();
    if (!rect.width || !rect.height) return;

    // 只给 static 定位的按钮添加 relative 宿主类；对于 fixed/absolute 元素（右下角发帖按钮、
    // 回到顶部按钮等）只添加裁剪类，否则 position:relative !important 会把它们拽回文档流并
    // 导致点击时按钮“消失”、甚至无法触发链接跳转。
    const computedPosition = window.getComputedStyle(target).position;
    if (computedPosition === 'static') target.classList.add('btn-ripple-host');
    else target.classList.add('btn-ripple-clip');
    const size = Math.max(rect.width, rect.height) * 1.15;
    const span = document.createElement('span');
    span.className = 'btn-ripple';
    span.style.width = size + 'px';
    span.style.height = size + 'px';
    span.style.left = (event.clientX - rect.left - size / 2) + 'px';
    span.style.top = (event.clientY - rect.top - size / 2) + 'px';
    target.appendChild(span);
    window.setTimeout(function () { span.remove(); }, 600);
  }, { passive: true });
}
