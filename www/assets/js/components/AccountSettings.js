import { ref, reactive, computed, onMounted } from 'vue';
import { appState, showToast } from '../core/store.js';
import { updateSessionUsername, updateSessionAvatar, clearSession } from '../core/storage.js';
import { navigate } from '../core/router.js';
import { initialOf, avatarTone, roleLabel, formatDateTime } from '../core/utils.js';
import { getUserDetail, updateUsername, updateBio, updatePassword, uploadAvatar } from '../services/user.js';

export default {
  name: 'AccountSettings',
  setup: function () {
    const session = computed(function () { return appState.session; });
    const userId = computed(function () {
      return session.value && session.value.user ? session.value.user.userId : null;
    });

    const loading = ref(true);
    const loadError = ref('');
    const profile = ref(null);

    const username = ref('');
    const usernameError = ref('');
    const usernameSaving = ref(false);
    const usernameCount = computed(function () { return Array.from(username.value).length; });
    const usernameDirty = computed(function () {
      return !profile.value || username.value.trim() !== String(profile.value.username || '');
    });

    const bio = ref('');
    const bioError = ref('');
    const bioSaving = ref(false);
    const bioCount = computed(function () { return Array.from(bio.value).length; });
    const bioDirty = computed(function () {
      return !profile.value || bio.value !== String(profile.value.bio || '');
    });

    const password = reactive({ old: '', next: '', confirm: '' });
    const passwordErrors = reactive({ old: '', next: '', confirm: '', general: '' });
    const showOld = ref(false);
    const showNext = ref(false);
    const showConfirm = ref(false);
    const passwordSaving = ref(false);

    const avatarUploading = ref(false);
    const avatarError = ref('');
    const avatarInput = ref(null);

    function pickAvatar() {
      if (avatarUploading.value) return;
      avatarError.value = '';
      if (avatarInput.value) {
        avatarInput.value.value = '';
        avatarInput.value.click();
      }
    }

    async function onAvatarPick(event) {
      const input = event && event.target;
      const file = input && input.files && input.files[0];
      if (input) input.value = '';
      if (!file) return;
      if (!/^image\/(jpeg|png|gif|webp)$/i.test(file.type)) {
        avatarError.value = '仅支持 JPG、PNG、GIF、WebP 图片';
        showToast(avatarError.value, 'error');
        return;
      }
      if (file.size > 5 * 1024 * 1024) {
        avatarError.value = '单张图片不能超过 5MB';
        showToast(avatarError.value, 'error');
        return;
      }
      avatarUploading.value = true;
      avatarError.value = '';
      try {
        const data = await uploadAvatar(file);
        if (!data || !data.avatarUrl) throw new Error('服务器返回的数据不完整');
        profile.value = Object.assign({}, profile.value, { avatarUrl: data.avatarUrl });
        updateSessionAvatar(data.avatarUrl);
        showToast(data.message || '头像上传成功', 'success');
      } catch (error) {
        avatarError.value = (error && error.message) || '头像上传失败，请稍后重试';
        showToast(avatarError.value, 'error');
      } finally {
        avatarUploading.value = false;
      }
    }

    async function loadProfile() {
      if (!userId.value) { loading.value = false; return; }
      loading.value = true;
      loadError.value = '';
      try {
        const data = await getUserDetail(userId.value);
        profile.value = data;
        username.value = data.username || '';
        bio.value = data.bio || '';
      } catch (error) {
        loadError.value = (error && error.message) || '账号信息加载失败，请稍后重试';
      } finally {
        loading.value = false;
      }
    }

    function onUsernameInput() {
      usernameError.value = '';
    }

    async function saveUsername() {
      if (usernameSaving.value || !profile.value) return;
      usernameError.value = '';
      const value = username.value.trim();
      const count = Array.from(value).length;
      if (!value) { usernameError.value = '请输入用户名'; return; }
      if (count < 3 || count > 20) { usernameError.value = '用户名长度需在 3-20 个字符之间'; return; }
      if (value === profile.value.username) { usernameError.value = '新用户名不能与原用户名相同'; return; }
      usernameSaving.value = true;
      try {
        const data = await updateUsername(value);
        const nextName = data && data.username ? data.username : value;
        profile.value = Object.assign({}, profile.value, { username: nextName });
        username.value = nextName;
        updateSessionUsername(nextName);
        showToast((data && data.message) || '用户名修改成功', 'success');
      } catch (error) {
        usernameError.value = (error && error.message) || '用户名修改失败，请稍后重试';
      } finally {
        usernameSaving.value = false;
      }
    }

    function onBioInput() {
      bioError.value = '';
    }

    async function saveBio() {
      if (bioSaving.value || !profile.value) return;
      bioError.value = '';
      if (bioCount.value > 200) { bioError.value = '个人简介不能超过 200 个字符'; return; }
      if (bio.value === String(profile.value.bio || '')) { bioError.value = '原简介和新简介不能相同'; return; }
      bioSaving.value = true;
      try {
        const data = await updateBio(bio.value);
        const nextBio = data && typeof data.bio === 'string' ? data.bio : bio.value;
        profile.value = Object.assign({}, profile.value, { bio: nextBio });
        bio.value = nextBio;
        showToast((data && data.message) || '个人简介修改成功', 'success');
      } catch (error) {
        bioError.value = (error && error.message) || '个人简介修改失败，请稍后重试';
      } finally {
        bioSaving.value = false;
      }
    }

    function clearPasswordError(field) {
      passwordErrors[field] = '';
      passwordErrors.general = '';
    }

    function validatePassword() {
      passwordErrors.old = '';
      passwordErrors.next = '';
      passwordErrors.confirm = '';
      passwordErrors.general = '';
      if (!password.old) passwordErrors.old = '请输入当前密码';
      if (!password.next) passwordErrors.next = '请输入新密码';
      else if (password.next.length < 6) passwordErrors.next = '新密码长度至少为 6 位';
      else if (password.next === password.old) passwordErrors.next = '新密码不能与当前密码相同';
      if (!password.confirm) passwordErrors.confirm = '请再次输入新密码';
      else if (password.confirm !== password.next) passwordErrors.confirm = '两次输入的新密码不一致';
      return !passwordErrors.old && !passwordErrors.next && !passwordErrors.confirm;
    }

    async function savePassword() {
      if (passwordSaving.value) return;
      if (!validatePassword()) return;
      passwordSaving.value = true;
      try {
        const data = await updatePassword(password.old, password.next);
        password.old = '';
        password.next = '';
        password.confirm = '';
        clearSession();
        showToast((data && data.message) || '密码修改成功，请重新登录', 'success');
        navigate('/auth', { redirect: '/me?tab=settings' });
      } catch (error) {
        const message = (error && error.message) || '密码修改失败，请稍后重试';
        if (message.indexOf('原密码不正确') >= 0) passwordErrors.old = message;
        else if (message.indexOf('新密码') >= 0) passwordErrors.next = message;
        else passwordErrors.general = message;
      } finally {
        passwordSaving.value = false;
      }
    }

    onMounted(loadProfile);

    return {
      loading: loading,
      loadError: loadError,
      profile: profile,
      loadProfile: loadProfile,
      username: username,
      usernameError: usernameError,
      usernameSaving: usernameSaving,
      usernameCount: usernameCount,
      usernameDirty: usernameDirty,
      onUsernameInput: onUsernameInput,
      saveUsername: saveUsername,
      bio: bio,
      bioError: bioError,
      bioSaving: bioSaving,
      bioCount: bioCount,
      bioDirty: bioDirty,
      onBioInput: onBioInput,
      saveBio: saveBio,
      password: password,
      passwordErrors: passwordErrors,
      showOld: showOld,
      showNext: showNext,
      showConfirm: showConfirm,
      passwordSaving: passwordSaving,
      clearPasswordError: clearPasswordError,
      savePassword: savePassword,
      avatarUploading: avatarUploading,
      avatarError: avatarError,
      avatarInput: avatarInput,
      pickAvatar: pickAvatar,
      onAvatarPick: onAvatarPick,
      initialOf: initialOf,
      avatarTone: avatarTone,
      roleLabel: roleLabel,
      formatDateTime: formatDateTime
    };
  },
  template: `
    <div class="account-settings">
      <div v-if="loading" class="state-card settings-state">
        <span class="state-icon"><UiIcon name="user" :size="28" /></span>
        <p class="state-title">正在加载账号信息…</p>
      </div>

      <div v-else-if="loadError" class="state-card error-state settings-state">
        <span class="state-icon"><UiIcon name="alert" :size="28" /></span>
        <h3 class="state-title">加载失败</h3>
        <p class="state-text">{{ loadError }}</p>
        <button class="btn btn-primary" type="button" @click="loadProfile">重新加载</button>
      </div>

      <div v-else-if="profile" class="settings-stack">
        <section class="settings-profile" aria-label="账号概览">
          <span class="avatar settings-avatar" :class="'tone-' + avatarTone(profile.username)">
            <img v-if="profile.avatarUrl" class="avatar-img" :src="profile.avatarUrl" alt="头像" />
            <template v-else>{{ initialOf(profile.username) }}</template>
          </span>
          <div class="settings-profile-main">
            <div class="settings-profile-name">
              <strong>{{ profile.username }}</strong>
              <span class="badge badge--forum">{{ roleLabel(profile.role) }}</span>
            </div>
            <p class="settings-profile-meta">ID #{{ profile.id }} · 加入于 {{ formatDateTime(profile.createdAt) }}</p>
            <p class="settings-profile-bio" :class="{ 'is-empty': !profile.bio }">{{ profile.bio || '还没有填写个人简介' }}</p>
          </div>
        </section>

        <section class="settings-card" aria-label="个人头像">
          <header class="settings-card-head">
            <div class="settings-card-title"><UiIcon name="image" :size="18" /><h2>个人头像</h2></div>
            <p class="settings-card-sub">上传后会在顶部栏、帖子、评论和个人主页显示；支持 JPG、PNG、GIF、WebP，单张不超过 5MB。</p>
          </header>
          <div class="avatar-upload-row">
            <span class="avatar settings-avatar avatar-upload-preview" :class="'tone-' + avatarTone(profile.username)">
              <img v-if="profile.avatarUrl" class="avatar-img" :src="profile.avatarUrl" alt="头像预览" />
              <template v-else>{{ initialOf(profile.username) }}</template>
            </span>
            <div class="avatar-upload-actions">
              <button class="btn btn-primary" type="button" :disabled="avatarUploading" @click="pickAvatar">
                <span v-if="avatarUploading" class="spinner" aria-hidden="true"></span>
                <span>{{ avatarUploading ? '上传中…' : (profile.avatarUrl ? '更换头像' : '上传头像') }}</span>
              </button>
              <input ref="avatarInput" class="sr-only" type="file" accept="image/jpeg,image/png,image/gif,image/webp" aria-label="选择头像图片" @change="onAvatarPick" />
              <p v-if="avatarError" class="field-error" role="alert">{{ avatarError }}</p>
              <p v-else class="form-hint">点击按钮选择图片，上传成功后立即生效。</p>
            </div>
          </div>
        </section>

        <section class="settings-card">
          <header class="settings-card-head">
            <div class="settings-card-title"><UiIcon name="edit" :size="18" /><h2>用户名</h2></div>
            <p class="settings-card-sub">修改后，你之前发布的帖子也会显示新的用户名。</p>
          </header>
          <form class="settings-form" novalidate @submit.prevent="saveUsername">
            <div class="form-field" :class="{ hasError: usernameError }">
              <div class="field-label-row">
                <label for="settings-username">用户名</label>
                <span class="char-counter">{{ usernameCount }}/20</span>
              </div>
              <input id="settings-username" v-model="username" class="input input--plain" type="text" name="username" autocomplete="username" maxlength="20" placeholder="请输入用户名" :aria-invalid="usernameError ? 'true' : 'false'" @input="onUsernameInput" />
              <transition name="field-error"><p v-if="usernameError" class="field-error" role="alert">{{ usernameError }}</p></transition>
            </div>
            <div class="settings-form-actions">
              <button class="btn btn-primary" type="submit" :disabled="usernameSaving || !usernameDirty">
                <span v-if="usernameSaving" class="spinner" aria-hidden="true"></span>
                <span>{{ usernameSaving ? '保存中…' : '保存用户名' }}</span>
              </button>
            </div>
          </form>
        </section>

        <section class="settings-card">
          <header class="settings-card-head">
            <div class="settings-card-title"><UiIcon name="comment" :size="18" /><h2>个人简介</h2></div>
            <p class="settings-card-sub">用一段话介绍自己，最多 200 个字符。</p>
          </header>
          <form class="settings-form" novalidate @submit.prevent="saveBio">
            <div class="form-field" :class="{ hasError: bioError }">
              <div class="field-label-row">
                <label for="settings-bio">个人简介</label>
                <span class="char-counter">{{ bioCount }}/200</span>
              </div>
              <textarea id="settings-bio" v-model="bio" class="textarea settings-bio" name="bio" rows="4" maxlength="200" placeholder="介绍一下自己吧…" :aria-invalid="bioError ? 'true' : 'false'" @input="onBioInput"></textarea>
              <transition name="field-error"><p v-if="bioError" class="field-error" role="alert">{{ bioError }}</p></transition>
            </div>
            <div class="settings-form-actions">
              <button class="btn btn-primary" type="submit" :disabled="bioSaving || !bioDirty">
                <span v-if="bioSaving" class="spinner" aria-hidden="true"></span>
                <span>{{ bioSaving ? '保存中…' : '保存简介' }}</span>
              </button>
            </div>
          </form>
        </section>

        <section class="settings-card">
          <header class="settings-card-head">
            <div class="settings-card-title"><UiIcon name="lock" :size="18" /><h2>修改密码</h2></div>
            <p class="settings-card-sub">需要先验证当前密码。修改成功后需要使用新密码重新登录。</p>
          </header>
          <form class="settings-form" novalidate @submit.prevent="savePassword">
            <div class="form-field" :class="{ hasError: passwordErrors.old }">
              <label for="settings-old-password">当前密码</label>
              <div class="input-wrap has-toggle">
                <span class="input-icon"><UiIcon name="lock" :size="18" /></span>
                <input id="settings-old-password" v-model="password.old" class="input" :type="showOld ? 'text' : 'password'" name="currentPassword" autocomplete="current-password" placeholder="请输入当前密码" :aria-invalid="passwordErrors.old ? 'true' : 'false'" @input="clearPasswordError('old')" />
                <button class="password-toggle" type="button" :aria-label="showOld ? '隐藏当前密码' : '显示当前密码'" @click="showOld = !showOld">
                  <UiIcon :name="showOld ? 'eyeOff' : 'eye'" :size="18" />
                </button>
              </div>
              <transition name="field-error"><p v-if="passwordErrors.old" class="field-error" role="alert">{{ passwordErrors.old }}</p></transition>
            </div>

            <div class="form-field" :class="{ hasError: passwordErrors.next }">
              <label for="settings-new-password">新密码</label>
              <div class="input-wrap has-toggle">
                <span class="input-icon"><UiIcon name="lock" :size="18" /></span>
                <input id="settings-new-password" v-model="password.next" class="input" :type="showNext ? 'text' : 'password'" name="newPassword" autocomplete="new-password" placeholder="请输入新密码，至少 6 位" :aria-invalid="passwordErrors.next ? 'true' : 'false'" @input="clearPasswordError('next')" />
                <button class="password-toggle" type="button" :aria-label="showNext ? '隐藏新密码' : '显示新密码'" @click="showNext = !showNext">
                  <UiIcon :name="showNext ? 'eyeOff' : 'eye'" :size="18" />
                </button>
              </div>
              <transition name="field-error"><p v-if="passwordErrors.next" class="field-error" role="alert">{{ passwordErrors.next }}</p></transition>
            </div>

            <div class="form-field" :class="{ hasError: passwordErrors.confirm }">
              <label for="settings-confirm-password">确认新密码</label>
              <div class="input-wrap has-toggle">
                <span class="input-icon"><UiIcon name="lock" :size="18" /></span>
                <input id="settings-confirm-password" v-model="password.confirm" class="input" :type="showConfirm ? 'text' : 'password'" name="confirmPassword" autocomplete="new-password" placeholder="请再次输入新密码" :aria-invalid="passwordErrors.confirm ? 'true' : 'false'" @input="clearPasswordError('confirm')" />
                <button class="password-toggle" type="button" :aria-label="showConfirm ? '隐藏确认密码' : '显示确认密码'" @click="showConfirm = !showConfirm">
                  <UiIcon :name="showConfirm ? 'eyeOff' : 'eye'" :size="18" />
                </button>
              </div>
              <transition name="field-error"><p v-if="passwordErrors.confirm" class="field-error" role="alert">{{ passwordErrors.confirm }}</p></transition>
            </div>

            <transition name="alert">
              <div v-if="passwordErrors.general" class="form-alert" role="alert">
                <UiIcon name="alert" :size="18" />
                <span>{{ passwordErrors.general }}</span>
              </div>
            </transition>

            <div class="settings-form-actions">
              <button class="btn btn-primary" type="submit" :disabled="passwordSaving">
                <span v-if="passwordSaving" class="spinner" aria-hidden="true"></span>
                <span>{{ passwordSaving ? '修改中…' : '修改密码' }}</span>
              </button>
            </div>
          </form>
        </section>
      </div>
    </div>
  `
};
