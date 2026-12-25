import { ref, reactive, computed, onMounted, onBeforeUnmount } from 'vue';
import { appState, showToast } from '../core/store.js';
import { navigate } from '../core/router.js';
import { saveSession } from '../core/storage.js';
import { login, register, sendRegisterEmailCode, getAuthConfig } from '../services/auth.js';

export default {
  name: 'AuthPage',
  props: { route: { type: Object, default: function () { return {}; } } },
  setup: function (props) {
    const initialMode = props.route && props.route.query && props.route.query.mode === 'register' ? 'register' : 'login';
    const mode = ref(initialMode);
    const form = reactive({
      username: '',
      password: '',
      confirm: '',
      email: '',
      emailCode: '',
      captcha: '',
      remember: true
    });
    const errors = reactive({
      username: '',
      password: '',
      confirm: '',
      email: '',
      emailCode: '',
      captcha: '',
      general: ''
    });
    const loading = ref(false);
    const showPassword = ref(false);
    const formShake = ref(false);
    const captchaRef = ref(null);
    const session = computed(function () { return appState.session; });
    const codeSending = ref(false);
    const codeCooldown = ref(0);
    const emailCodeRequired = ref(true);
    const codeButtonText = computed(function () {
      if (codeSending.value) return '发送中...';
      if (codeCooldown.value > 0) return codeCooldown.value + 's 后重发';
      return '发送验证码';
    });
    let shakeTimer = null;
    let codeTimer = null;

    /* 背景随机二次元人物图：每次打开都换一张；加载失败则回退到渐变底色 */
    const AUTH_BG_API = 'https://www.loliapi.com/acg/pc/';
    const bgSrc = ref('');
    const bgReady = ref(false);
    const bgFailed = ref(false);

    function loadBackground() {
      bgSrc.value = AUTH_BG_API + '?t=' + Date.now() + '-' + Math.floor(Math.random() * 1e6);
    }

    function onBgLoad() { bgReady.value = true; }
    function onBgError() { bgFailed.value = true; }

    async function loadAuthConfig() {
      try {
        const data = await getAuthConfig();
        if (data && typeof data.requireEmailCode === 'boolean') {
          emailCodeRequired.value = data.requireEmailCode;
          if (!emailCodeRequired.value) {
            errors.emailCode = '';
            form.emailCode = '';
            stopCodeCooldown();
          }
        }
      } catch (error) { /* 接口失败时保持默认的验证码流程 */ }
    }

    onMounted(function () { loadBackground(); loadAuthConfig(); });
    onBeforeUnmount(function () {
      window.clearTimeout(shakeTimer);
      stopCodeCooldown();
    });

    function clearError(field) {
      if (field === 'general') {
        errors.general = '';
        return;
      }
      errors[field] = '';
      if (errors.general) errors.general = '';
    }

    function clearErrors() {
      Object.keys(errors).forEach(function (key) { errors[key] = ''; });
    }

    function triggerShake() {
      formShake.value = false;
      window.clearTimeout(shakeTimer);
      window.setTimeout(function () { formShake.value = true; }, 1);
      shakeTimer = window.setTimeout(function () { formShake.value = false; }, 520);
    }

    function validateField(field) {
      const value = String(form[field] || '').trim();
      if (field === 'username') {
        if (!value) errors.username = '请输入账户名';
        else if (mode.value === 'register' && (Array.from(value).length < 3 || Array.from(value).length > 20)) errors.username = '账户名长度需在 3-20 个字符之间';
        else errors.username = '';
      } else if (field === 'password') {
        if (!form.password) errors.password = '请输入密码';
        else if (mode.value === 'register' && form.password.length < 6) errors.password = '密码长度至少为 6 位';
        else errors.password = '';
      } else if (field === 'confirm') {
        if (mode.value !== 'register') errors.confirm = '';
        else if (!form.confirm) errors.confirm = '请再次输入密码';
        else if (form.confirm !== form.password) errors.confirm = '两次输入的密码不一致';
        else errors.confirm = '';
      } else if (field === 'email') {
        if (mode.value !== 'register') errors.email = '';
        else if (!value) errors.email = '请输入邮箱地址';
        else if (!/^[^\s@]+@[^\s@]+\.[^\s@]+$/.test(value)) errors.email = '邮箱格式不正确';
        else errors.email = '';
      } else if (field === 'emailCode') {
        if (mode.value !== 'register' || !emailCodeRequired.value) errors.emailCode = '';
        else if (!value) errors.emailCode = '请输入邮箱验证码';
        else if (!/^\d{6}$/.test(value)) errors.emailCode = '请输入 6 位邮箱验证码';
        else errors.emailCode = '';
      } else if (field === 'captcha') {
        if (mode.value !== 'login') errors.captcha = '';
        else if (!value) errors.captcha = '请输入验证码';
        else if (!captchaRef.value || !captchaRef.value.validate(value)) errors.captcha = '验证码错误，请重新输入';
        else errors.captcha = '';
      }
      return !errors[field];
    }

    function validateAll() {
      errors.general = '';
      const registerFields = ['username', 'password', 'confirm', 'email'];
      if (emailCodeRequired.value) registerFields.push('emailCode');
      const fields = mode.value === 'login'
        ? ['username', 'password', 'captcha']
        : registerFields;
      let valid = true;
      fields.forEach(function (field) {
        if (!validateField(field)) valid = false;
      });
      return valid;
    }

    function refreshCaptcha() {
      form.captcha = '';
      if (captchaRef.value) captchaRef.value.refresh();
      errors.captcha = '';
    }

    function stopCodeCooldown() {
      if (codeTimer !== null) {
        window.clearInterval(codeTimer);
        codeTimer = null;
      }
      codeCooldown.value = 0;
    }

    function startCodeCooldown(seconds) {
      stopCodeCooldown();
      codeCooldown.value = Math.max(1, Math.ceil(Number(seconds) || 60));
      codeTimer = window.setInterval(function () {
        if (codeCooldown.value <= 1) {
          stopCodeCooldown();
        } else {
          codeCooldown.value -= 1;
        }
      }, 1000);
    }

    async function sendCode() {
      if (!emailCodeRequired.value) return;
      if (mode.value !== 'register' || codeSending.value || codeCooldown.value > 0) return;
      errors.emailCode = '';
      errors.general = '';
      if (!validateField('email')) return;
      codeSending.value = true;
      try {
        const data = await sendRegisterEmailCode(form.email.trim());
        startCodeCooldown((data && data.retryAfter) || 60);
        showToast((data && data.message) || '验证码已发送，请查收邮箱', 'success');
      } catch (requestError) {
        const message = (requestError && requestError.message) || '验证码发送失败，请稍后重试';
        const retryAfter = Number(requestError && requestError.payload && requestError.payload.retryAfter);
        if (requestError && requestError.status === 429 && retryAfter > 0) {
          startCodeCooldown(retryAfter);
          errors.email = message;
        } else if (requestError && requestError.status === 400) {
          errors.email = message;
        } else {
          errors.emailCode = message;
        }
        showToast(message, 'error');
      } finally {
        codeSending.value = false;
      }
    }

    function switchMode(nextMode) {
      if (loading.value || codeSending.value || mode.value === nextMode) return;
      mode.value = nextMode;
      clearErrors();
      showPassword.value = false;
      form.password = '';
      form.confirm = '';
      form.email = '';
      form.emailCode = '';
      form.captcha = '';
      if (captchaRef.value) captchaRef.value.refresh();
    }

    function safeRedirect(value) {
      if (typeof value === 'string' && value.startsWith('/') && !value.startsWith('//') && !value.startsWith('/auth')) {
        return value;
      }
      return '/';
    }

    async function submit() {
      if (loading.value) return;
      errors.general = '';
      if (!validateAll()) {
        if (errors.captcha) {
          form.captcha = '';
          if (captchaRef.value) captchaRef.value.refresh();
        }
        triggerShake();
        return;
      }

      loading.value = true;
      const username = form.username.trim();
      try {
        let data;
        if (mode.value === 'login') {
          data = await login({ username: username, password: form.password });
        } else {
          const payload = { username: username, password: form.password, email: form.email.trim() };
          if (emailCodeRequired.value) payload.code = form.emailCode.trim();
          data = await register(payload);
        }
        if (!data || !data.accessToken || !data.refreshToken) {
          throw new Error('服务器返回的数据不完整');
        }
        saveSession({
          accessToken: data.accessToken,
          refreshToken: data.refreshToken,
          username: username,
          remember: form.remember
        });
        showToast(mode.value === 'login' ? '登录成功，欢迎回来！' : '注册成功，欢迎加入校园墙！', 'success');
        const redirect = props.route && props.route.query && props.route.query.redirect;
        navigate(safeRedirect(redirect));
      } catch (requestError) {
        errors.general = (requestError && requestError.message) || '操作失败，请稍后重试';
        form.password = '';
        form.captcha = '';
        if (mode.value === 'register') form.confirm = '';
        if (captchaRef.value) captchaRef.value.refresh();
        triggerShake();
      } finally {
        loading.value = false;
      }
    }

    return {
      mode: mode,
      form: form,
      errors: errors,
      loading: loading,
      showPassword: showPassword,
      formShake: formShake,
      captchaRef: captchaRef,
      session: session,
      clearError: clearError,
      validateField: validateField,
      switchMode: switchMode,
      refreshCaptcha: refreshCaptcha,
      sendCode: sendCode,
      codeSending: codeSending,
      codeCooldown: codeCooldown,
      codeButtonText: codeButtonText,
      emailCodeRequired: emailCodeRequired,
      submit: submit,
      bgSrc: bgSrc,
      bgReady: bgReady,
      bgFailed: bgFailed,
      onBgLoad: onBgLoad,
      onBgError: onBgError
    };
  },
  template: `
    <div class="auth-page">
      <div class="auth-bg" aria-hidden="true">
        <img v-if="bgSrc && !bgFailed" class="auth-bg-img" :class="{ ready: bgReady }" :src="bgSrc" alt="" referrerpolicy="no-referrer" @load="onBgLoad" @error="onBgError" />
      </div>
      <main class="auth-layout">
        <aside class="auth-brand" aria-label="校园墙简介">
          <img v-if="bgSrc && !bgFailed" class="auth-brand-photo" :class="{ ready: bgReady }" :src="bgSrc" alt="" aria-hidden="true" referrerpolicy="no-referrer" @load="onBgLoad" @error="onBgError" />
          <span class="auth-brand-scrim" aria-hidden="true"></span>
          <div class="auth-brand-head">
            <span class="auth-brand-badge"><img src="./assets/images/school-logo.png" alt="" /></span>
            <span class="auth-brand-name">南浔高级中学校园墙</span>
          </div>
          <div class="auth-brand-body">
            <p class="auth-brand-kicker">NANXUN HIGH SCHOOL · CAMPUS WALL</p>
            <p class="auth-brand-title">连接每一位浔高学子<br>记录校园里的每一份热爱</p>
            <p class="auth-brand-desc">校园动态、话题讨论和同好交流，都在这里发生。一个属于我们自己的校园社区。</p>
            <ul class="auth-brand-points">
              <li><span class="auth-brand-point-icon"><UiIcon name="grid" :size="16" /></span><span>校园动态、瓦友墙、GO友墙，一站逛遍</span></li>
              <li><span class="auth-brand-point-icon"><UiIcon name="comment" :size="16" /></span><span>发帖、回复、点赞、收藏，随时开聊</span></li>
              <li><span class="auth-brand-point-icon"><UiIcon name="heart" :size="16" /></span><span>记录校园里的每一份热爱</span></li>
            </ul>
          </div>
          <p class="auth-brand-foot">南浔高级中学 · 校园墙</p>
          <img class="auth-brand-watermark" src="./assets/images/school-logo.png" alt="" aria-hidden="true" />
        </aside>

        <section class="auth-panel">
          <div class="auth-card" :class="{ shaking: formShake }">
            <header class="auth-form-head">
              <h1 class="auth-card-title">{{ mode === 'login' ? '欢迎回来' : '加入校园墙' }}</h1>
              <p class="auth-card-sub">{{ mode === 'login' ? '登录你的账号，继续逛校园墙' : '填写信息，创建你的校园墙账号' }}</p>
            </header>

              <div class="auth-tabs" role="tablist" aria-label="登录或注册">
                <button class="auth-tab" :class="{ active: mode === 'login' }" type="button" role="tab" :aria-selected="mode === 'login' ? 'true' : 'false'" @click="switchMode('login')">登录</button>
                <button class="auth-tab" :class="{ active: mode === 'register' }" type="button" role="tab" :aria-selected="mode === 'register' ? 'true' : 'false'" @click="switchMode('register')">注册</button>
                <span class="auth-tab-indicator" :style="{ transform: mode === 'login' ? 'translateX(0)' : 'translateX(100%)' }" aria-hidden="true"></span>
              </div>

              <transition name="swap" mode="out-in">
                <form :key="mode" class="auth-form" novalidate @submit.prevent="submit">
                  <transition name="alert">
                    <div v-if="errors.general" class="form-alert" role="alert">
                      <UiIcon name="alert" :size="18" />
                      <span>{{ errors.general }}</span>
                    </div>
                  </transition>

                  <div class="form-field" :class="{ hasError: errors.username }">
                    <label for="auth-username">账户名</label>
                    <div class="input-wrap">
                      <span class="input-icon"><UiIcon name="user" :size="18" /></span>
                      <input id="auth-username" v-model="form.username" class="input" type="text" name="username" autocomplete="username" placeholder="请输入账户名" :aria-invalid="errors.username ? 'true' : 'false'" @input="clearError('username')" @blur="validateField('username')" />
                    </div>
                    <transition name="field-error"><p v-if="errors.username" class="field-error">{{ errors.username }}</p></transition>
                  </div>

                  <div class="form-field" :class="{ hasError: errors.password }">
                    <label for="auth-password">密码</label>
                    <div class="input-wrap has-toggle">
                      <span class="input-icon"><UiIcon name="lock" :size="18" /></span>
                      <input id="auth-password" v-model="form.password" class="input" :type="showPassword ? 'text' : 'password'" name="password" :autocomplete="mode === 'login' ? 'current-password' : 'new-password'" placeholder="请输入密码" :aria-invalid="errors.password ? 'true' : 'false'" @input="clearError('password')" @blur="validateField('password')" />
                      <button class="password-toggle" type="button" :aria-label="showPassword ? '隐藏密码' : '显示密码'" @click="showPassword = !showPassword">
                        <UiIcon :name="showPassword ? 'eyeOff' : 'eye'" :size="18" />
                      </button>
                    </div>
                    <transition name="field-error"><p v-if="errors.password" class="field-error">{{ errors.password }}</p></transition>
                  </div>

                  <template v-if="mode === 'register'">
                    <div class="form-field" :class="{ hasError: errors.confirm }">
                      <label for="auth-confirm">确认密码</label>
                      <div class="input-wrap">
                        <span class="input-icon"><UiIcon name="lock" :size="18" /></span>
                        <input id="auth-confirm" v-model="form.confirm" class="input" :type="showPassword ? 'text' : 'password'" name="confirmPassword" autocomplete="new-password" placeholder="请再次输入密码" :aria-invalid="errors.confirm ? 'true' : 'false'" @input="clearError('confirm')" @blur="validateField('confirm')" />
                      </div>
                      <transition name="field-error"><p v-if="errors.confirm" class="field-error">{{ errors.confirm }}</p></transition>
                    </div>

                    <div class="form-field" :class="{ hasError: errors.email }">
                      <label for="auth-email">邮箱</label>
                      <div class="input-wrap">
                        <span class="input-icon"><UiIcon name="mail" :size="18" /></span>
                        <input id="auth-email" v-model="form.email" class="input" type="email" name="email" autocomplete="email" placeholder="请输入邮箱地址" :aria-invalid="errors.email ? 'true' : 'false'" @input="clearError('email')" @blur="validateField('email')" />
                      </div>
                      <transition name="field-error"><p v-if="errors.email" class="field-error">{{ errors.email }}</p></transition>
                    </div>

                    <div v-if="emailCodeRequired" class="form-field" :class="{ hasError: errors.emailCode }">
                      <label for="auth-email-code">邮箱验证码</label>
                      <div class="code-row">
                        <div class="input-wrap">
                          <span class="input-icon"><UiIcon name="shield" :size="18" /></span>
                          <input id="auth-email-code" v-model="form.emailCode" class="input" type="text" name="emailCode" maxlength="6" inputmode="numeric" autocomplete="one-time-code" placeholder="输入 6 位邮箱验证码" :aria-invalid="errors.emailCode ? 'true' : 'false'" @input="clearError('emailCode')" @blur="validateField('emailCode')" />
                        </div>
                        <button class="code-send-btn" type="button" :disabled="codeSending || codeCooldown > 0" @click="sendCode">{{ codeButtonText }}</button>
                      </div>
                      <transition name="field-error"><p v-if="errors.emailCode" class="field-error">{{ errors.emailCode }}</p></transition>
                    </div>
                  </template>

                  <div v-if="mode === 'login'" class="form-field" :class="{ hasError: errors.captcha }">
                    <label for="auth-captcha">图形验证码</label>
                    <div class="captcha-row">
                      <div class="input-wrap">
                        <span class="input-icon"><UiIcon name="shield" :size="18" /></span>
                        <input id="auth-captcha" v-model="form.captcha" class="input" type="text" name="captcha" maxlength="4" autocomplete="off" autocapitalize="characters" spellcheck="false" placeholder="输入右侧验证码" :aria-invalid="errors.captcha ? 'true' : 'false'" @input="clearError('captcha')" @blur="validateField('captcha')" />
                      </div>
                      <CaptchaBox ref="captchaRef" />
                    </div>
                    <div class="captcha-foot">
                      <transition name="field-error"><p v-if="errors.captcha" class="field-error">{{ errors.captcha }}</p></transition>
                      <button class="captcha-refresh" type="button" @click="refreshCaptcha">换一张</button>
                    </div>
                  </div>

                  <label class="remember-row">
                    <input v-model="form.remember" type="checkbox" />
                    <span class="checkbox-ui" aria-hidden="true"></span>
                    <span>在此设备保持登录</span>
                  </label>

                  <button class="submit-btn" type="submit" :disabled="loading">
                    <span v-if="loading" class="spinner" aria-hidden="true"></span>
                    <span>{{ loading ? (mode === 'login' ? '登录中...' : '注册中...') : (mode === 'login' ? '登录' : '注册并登录') }}</span>
                  </button>

                  <p class="switch-line">
                    {{ mode === 'login' ? '还没有账号？' : '已经有账号了？' }}
                    <button class="link-btn" type="button" @click="switchMode(mode === 'login' ? 'register' : 'login')">{{ mode === 'login' ? '立即注册' : '去登录' }}</button>
                  </p>
                </form>
              </transition>
            </div>
          <p class="auth-footer-note">连接每一位浔高学子 · 记录校园里的每一份热爱</p>
        </section>
      </main>
    </div>
  `
};
