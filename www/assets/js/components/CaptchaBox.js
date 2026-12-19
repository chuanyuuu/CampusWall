import { ref, onMounted } from 'vue';

/**
 * 前端图形验证码，纯前端校验（点击画布可换一张）。
 */
export default {
  name: 'CaptchaBox',
  setup: function (props, context) {
    const canvasRef = ref(null);
    const code = ref('');
    const alphabet = 'ABCDEFGHJKLMNPQRSTUVWXYZ23456789';

    function generateCode() {
      let result = '';
      for (let i = 0; i < 4; i++) {
        result += alphabet[Math.floor(Math.random() * alphabet.length)];
      }
      return result;
    }

    function draw() {
      const canvas = canvasRef.value;
      if (!canvas) return;
      const ctx = canvas.getContext('2d');
      const width = canvas.width;
      const height = canvas.height;

      ctx.clearRect(0, 0, width, height);
      const gradient = ctx.createLinearGradient(0, 0, width, height);
      gradient.addColorStop(0, '#e8f5fe');
      gradient.addColorStop(1, '#d5edff');
      ctx.fillStyle = gradient;
      ctx.fillRect(0, 0, width, height);

      for (let i = 0; i < 46; i++) {
        ctx.fillStyle = 'rgba(29,155,240,' + (0.06 + Math.random() * 0.18).toFixed(2) + ')';
        ctx.beginPath();
        ctx.arc(Math.random() * width, Math.random() * height, Math.random() * 2.4 + 1, 0, Math.PI * 2);
        ctx.fill();
      }

      for (let i = 0; i < 4; i++) {
        ctx.strokeStyle = 'rgba(29,155,240,' + (0.14 + Math.random() * 0.2).toFixed(2) + ')';
        ctx.lineWidth = 2;
        ctx.beginPath();
        ctx.moveTo(Math.random() * width, Math.random() * height);
        ctx.quadraticCurveTo(Math.random() * width, Math.random() * height, Math.random() * width, Math.random() * height);
        ctx.stroke();
      }

      const chars = code.value.split('');
      const colors = ['#0f6fb5', '#1d9bf0', '#0b7fc4', '#155e91'];
      const step = (width - 36) / chars.length;
      ctx.textAlign = 'center';
      ctx.textBaseline = 'middle';
      chars.forEach(function (character, index) {
        ctx.save();
        const x = 30 + step * index + step / 2;
        const y = height / 2 + (Math.random() * 12 - 6);
        ctx.translate(x, y);
        ctx.rotate(Math.random() * 0.46 - 0.23);
        ctx.font = 'bold ' + (46 + Math.floor(Math.random() * 8)) + 'px "Segoe UI", "PingFang SC", "Microsoft YaHei", sans-serif';
        ctx.fillStyle = colors[Math.floor(Math.random() * colors.length)];
        ctx.fillText(character, 0, 0);
        ctx.restore();
      });
    }

    function refresh() {
      code.value = generateCode();
      draw();
    }

    function validate(value) {
      return String(value || '').trim().toUpperCase() === code.value;
    }

    onMounted(function () { refresh(); });
    context.expose({ refresh: refresh, validate: validate });

    return { canvasRef: canvasRef, refresh: refresh };
  },
  template: '<canvas ref="canvasRef" class="captcha-canvas" width="232" height="88" role="img" aria-label="图形验证码，点击换一张" title="点击换一张" tabindex="0" @click="refresh" @keydown.enter.prevent="refresh" @keydown.space.prevent="refresh"></canvas>'
};
