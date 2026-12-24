/** 轻量视觉特效：点赞粒子、共享元素灯箱、滚动渐入 */

export function prefersReducedMotion() {
  return !!(window.matchMedia && window.matchMedia('(prefers-reduced-motion: reduce)').matches);
}

export function burstParticles(anchorEl, options) {
  if (!anchorEl || prefersReducedMotion()) return;
  const rect = anchorEl.getBoundingClientRect();
  const cx = rect.left + rect.width / 2;
  const cy = rect.top + rect.height / 2;
  const colors = (options && options.colors) || ['#ff6b8b', '#ff8c69', '#ffd166', '#7c8cff', '#4cc3ff'];
  const count = (options && options.count) || 10;
  for (let i = 0; i < count; i++) {
    const el = document.createElement('span');
    el.className = 'cw-particle';
    const size = 4 + Math.random() * 4;
    el.style.width = size + 'px';
    el.style.height = size + 'px';
    el.style.left = (cx - size / 2) + 'px';
    el.style.top = (cy - size / 2) + 'px';
    el.style.background = colors[i % colors.length];
    const angle = (Math.PI * 2 * i) / count + Math.random() * 0.5;
    const dist = 22 + Math.random() * 28;
    const dx = Math.cos(angle) * dist;
    const dy = Math.sin(angle) * dist - 10;
    document.body.appendChild(el);
    if (el.animate) {
      el.animate([
        { transform: 'translate(0, 0) scale(1)', opacity: 1 },
        { transform: 'translate(' + dx + 'px, ' + dy + 'px) scale(.35)', opacity: 0 }
      ], { duration: 520 + Math.random() * 220, easing: 'cubic-bezier(.2,.7,.3,1)' }).onfinish = function () { el.remove(); };
    }
    window.setTimeout(function () { if (el.parentNode) el.remove(); }, 900);
  }
}

export function openLightbox(img) {
  if (!img) return;
  const src = img.currentSrc || img.src;
  if (!src) return;
  window.dispatchEvent(new CustomEvent('cw:lightbox', {
    detail: { src: src, alt: img.alt || '', rect: img.getBoundingClientRect() }
  }));
}

export function initGlobalImageZoom() {
  if (window.__cwImageZoomBound) return;
  window.__cwImageZoomBound = true;
  document.addEventListener('click', function (event) {
    const target = event.target;
    if (!target || !target.closest) return;
    const img = target.closest('.post-media img, .attachment-image img, .md-preview img, .link-preview-thumb img');
    if (!img) return;
    event.preventDefault();
    event.stopPropagation();
    openLightbox(img);
  }, false);
}

export function initRevealObserver() {
  if (window.__cwRevealBound) return;
  window.__cwRevealBound = true;
  if (!('IntersectionObserver' in window)) {
    document.querySelectorAll('.reveal').forEach(function (el) { el.classList.add('is-in'); });
    return;
  }
  const io = new IntersectionObserver(function (entries) {
    entries.forEach(function (entry) {
      if (entry.isIntersecting) {
        entry.target.classList.add('is-in');
        io.unobserve(entry.target);
      }
    });
  }, { rootMargin: '0px 0px -4% 0px', threshold: 0.05 });

  function scan(scope) {
    (scope || document).querySelectorAll('.reveal:not(.is-in)').forEach(function (el) { io.observe(el); });
  }
  scan(document);
  const mo = new MutationObserver(function () { scan(document); });
  mo.observe(document.body, { childList: true, subtree: true });
}
