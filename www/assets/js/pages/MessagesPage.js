import { ref, computed, watch, onMounted, onBeforeUnmount, nextTick } from 'vue';
import { appState, showToast } from '../core/store.js';
import { rtState, onRealtime, wsSend, connectRealtime, isRealtimeOpen } from '../core/ws.js';
import { listConversations, getConversation, markConversationRead } from '../services/messages.js';
import { initialOf, avatarTone, timeAgo } from '../core/utils.js';

export default {
  name: 'MessagesPage',
  props: { route: { type: Object, default: function () { return {}; } } },
  setup: function (props) {
    const loggedIn = computed(function () { return !!(appState.session && appState.session.accessToken); });
    const myId = computed(function () {
      const user = appState.session && appState.session.user;
      return user ? Number(user.userId) || 0 : 0;
    });
    const peerId = computed(function () {
      const m = /^\/messages\/([^/]+)$/.exec(props.route.path || '');
      const n = m ? Number(m[1]) : 0;
      return n > 0 ? n : 0;
    });

    const conversations = ref([]);
    const convLoading = ref(false);
    const convError = ref('');
    const messages = ref([]);
    const msgLoading = ref(false);
    const msgError = ref('');
    const peer = ref(null);
    const draft = ref('');
    const sending = ref(false);
    const listRef = ref(null);
    const canSend = ref(true);
    const unanswered = ref(0);
    let convSeq = 0;
    let msgSeq = 0;
    let offRealtime = null;

    function scrollToBottom() {
      nextTick(function () {
        const el = listRef.value;
        if (!el) return;
        if (typeof el.scrollTo === 'function') el.scrollTo({ top: el.scrollHeight, behavior: 'smooth' });
        else el.scrollTop = el.scrollHeight;
      });
    }

    async function loadConversations() {
      if (!loggedIn.value) return;
      const seq = ++convSeq;
      convLoading.value = true;
      convError.value = '';
      try {
        const data = await listConversations();
        if (seq !== convSeq) return;
        conversations.value = (data && data.conversations) || [];
        if (data && typeof data.unreadTotal === 'number' && !peerId.value) rtState.unreadMessages = data.unreadTotal;
      } catch (error) {
        if (seq !== convSeq) return;
        convError.value = (error && error.message) || '加载私信列表失败';
      } finally {
        if (seq === convSeq) convLoading.value = false;
      }
    }

    async function markReadNow() {
      const id = peerId.value;
      if (!id) return;
      try {
        const res = await markConversationRead(id);
        if (res && typeof res.unreadTotal === 'number') rtState.unreadMessages = res.unreadTotal;
        conversations.value.forEach(function (c) {
          if (Number(c.peerId) === id) c.unread = 0;
        });
      } catch (error) { /* ignore */ }
    }

    async function loadConversation() {
      const id = peerId.value;
      if (!id || !loggedIn.value) { messages.value = []; peer.value = null; return; }
      const seq = ++msgSeq;
      msgLoading.value = true;
      msgError.value = '';
      messages.value = [];
      canSend.value = true;
      unanswered.value = 0;
      try {
        const data = await getConversation(id, { limit: 50 });
        if (seq !== msgSeq) return;
        messages.value = (data && data.messages) || [];
        peer.value = (data && data.peer) || { id: id, username: '同学 #' + id };
        canSend.value = data ? data.canSend !== false : true;
        unanswered.value = data && typeof data.unanswered === 'number' ? data.unanswered : 0;
        scrollToBottom();
        markReadNow();
      } catch (error) {
        if (seq !== msgSeq) return;
        peer.value = { id: id, username: '同学 #' + id };
        msgError.value = (error && error.message) || '加载聊天记录失败';
      } finally {
        if (seq === msgSeq) msgLoading.value = false;
      }
    }

    function send() {
      const text = draft.value.trim();
      const id = peerId.value;
      if (!text || !id || sending.value) return;
      if (!canSend.value) {
        showToast('未互关最多连发 3 条私信，等对方回复或互关后才能继续发', 'info');
        return;
      }
      if (!isRealtimeOpen()) {
        connectRealtime();
        showToast('连接已断开，正在重连，请稍后再发', 'error');
        return;
      }
      const ok = wsSend({ type: 'pm', to: id, content: text });
      if (!ok) { showToast('发送失败，请稍后再试', 'error'); return; }
      draft.value = '';
      sending.value = true;
      window.setTimeout(function () { sending.value = false; }, 300);
    }

    function onEvt(evt) {
      if (!evt || !evt.type) return;
      if (evt.type === 'pm') {
        if (evt.message && Number(evt.message.senderId) === peerId.value && peerId.value) {
          messages.value.push(evt.message);
          scrollToBottom();
          markReadNow();
          unanswered.value = 0;
          canSend.value = true;
        }
        if (evt.unread !== undefined) rtState.unreadMessages = Number(evt.unread) || 0;
        loadConversations();
      } else if (evt.type === 'read_receipt') {
        if (Number(evt.readerId) === peerId.value) {
          messages.value.forEach(function (item) {
            if (item.senderId === myId.value) item.isRead = true;
          });
        }
      } else if (evt.type === 'pm_sent') {
        if (evt.message && Number(evt.message.receiverId) === peerId.value && peerId.value) {
          messages.value.push(evt.message);
          scrollToBottom();
          if (!(peer.value && peer.value.isMutual)) {
            unanswered.value = unanswered.value + 1;
            canSend.value = unanswered.value < 3;
          }
        }
        loadConversations();
      }
    }

    watch(peerId, function () {
      if (loggedIn.value) {
        if (peerId.value) loadConversation();
        else loadConversations();
      }
    });
    watch(loggedIn, function () {
      if (loggedIn.value) {
        loadConversations();
        if (peerId.value) loadConversation();
      }
    });

    onMounted(function () {
      offRealtime = onRealtime(onEvt);
      if (loggedIn.value) {
        loadConversations();
        if (peerId.value) loadConversation();
      }
    });
    onBeforeUnmount(function () {
      if (offRealtime) offRealtime();
    });

    return {
      loggedIn: loggedIn,
      myId: myId,
      peerId: peerId,
      conversations: conversations,
      convLoading: convLoading,
      convError: convError,
      messages: messages,
      msgLoading: msgLoading,
      msgError: msgError,
      peer: peer,
      draft: draft,
      sending: sending,
      canSend: canSend,
      unanswered: unanswered,
      listRef: listRef,
      loadConversations: loadConversations,
      loadConversation: loadConversation,
      send: send,
      initialOf: initialOf,
      avatarTone: avatarTone,
      timeAgo: timeAgo
    };
  },
  template: `
    <div class="page-shell messages-page">
      <div class="layout">
        <SideBar />
        <main class="center-column" :class="{ 'center-column--chat': !!peerId }">
          <div class="detail-topbar">
            <a v-if="peerId" class="ghost-btn" href="#/messages"><UiIcon name="back" :size="18" /><span>全部私信</span></a>
            <a v-else class="ghost-btn" href="#/"><UiIcon name="back" :size="18" /><span>返回论坛</span></a>
            <a v-if="peerId" class="chat-peer-link" :href="'#/user/' + peerId" :title="'查看 ' + (peer ? peer.username : '') + ' 的主页'" aria-label="查看对方主页">
              <span class="avatar chat-peer-avatar" :class="'tone-' + avatarTone(peer ? peer.username : '')">{{ initialOf(peer ? peer.username : '') }}</span>
              <span class="chat-peer-name">{{ peer ? peer.username : '…' }}</span>
              <UiIcon name="chevronRight" :size="15" />
            </a>
            <span v-else class="muted-label">私信</span>
          </div>

          <div v-if="!loggedIn" class="state-card empty-state">
            <span class="state-icon"><UiIcon name="message" :size="28" /></span>
            <h3 class="state-title">登录后查看私信</h3>
            <p class="state-text">和同学的一对一私信，别人看不到。</p>
            <a class="btn btn-primary" href="#/auth?redirect=%2Fmessages">去登录</a>
          </div>

          <template v-else-if="!peerId">
            <div v-if="convError" class="state-card error-state">
              <span class="state-icon"><UiIcon name="alert" :size="28" /></span>
              <h3 class="state-title">加载失败</h3>
              <p class="state-text">{{ convError }}</p>
              <button class="btn btn-primary" type="button" @click="loadConversations">重试</button>
            </div>
            <div v-else-if="convLoading && !conversations.length" class="state-card">
              <span class="state-icon"><UiIcon name="clock" :size="28" /></span>
              <p class="state-title">正在加载私信…</p>
            </div>
            <div v-else-if="!conversations.length" class="state-card empty-state">
              <span class="state-icon"><UiIcon name="message" :size="28" /></span>
              <h3 class="state-title">还没有私信</h3>
              <p class="state-text">在同学的主页点「私信」就能开始聊天。</p>
            </div>
            <div v-else class="conv-list">
              <a v-for="c in conversations" :key="c.peerId" class="conv-row" :href="'#/messages/' + c.peerId">
                <span class="avatar" :class="'tone-' + avatarTone(c.peerName)">{{ initialOf(c.peerName) }}</span>
                <span class="conv-main">
                  <span class="conv-top"><span class="conv-name"><strong>{{ c.peerName }}</strong><span v-if="c.isMutual" class="conv-mutual">互关</span></span><span class="conv-time">{{ timeAgo(c.lastAt) }}</span></span>
                  <span class="conv-last">{{ c.lastMessage }}</span>
                </span>
                <span v-if="c.unread > 0" class="conv-badge">{{ c.unread > 99 ? '99+' : c.unread }}</span>
              </a>
            </div>
          </template>

          <template v-else>
            <div v-if="msgError" class="state-card error-state">
              <span class="state-icon"><UiIcon name="alert" :size="28" /></span>
              <h3 class="state-title">加载失败</h3>
              <p class="state-text">{{ msgError }}</p>
              <button class="btn btn-primary" type="button" @click="loadConversation">重试</button>
            </div>
            <div v-else-if="msgLoading" class="state-card">
              <span class="state-icon"><UiIcon name="clock" :size="28" /></span>
              <p class="state-title">正在加载聊天记录…</p>
            </div>
            <template v-else>
              <div class="chat-messages" ref="listRef">
                <p v-if="!messages.length" class="chat-empty">还没有聊天记录，打个招呼吧～</p>
                <div v-for="m in messages" :key="m.id" class="chat-msg" :class="{ 'chat-msg--mine': m.senderId === myId }">
                  <div class="chat-bubble">
                    <span class="chat-text">{{ m.content }}</span>
                    <span class="chat-meta-inline">{{ timeAgo(m.createdAt) }}<span v-if="m.senderId === myId && m.isRead" class="chat-check">✓✓</span></span>
                  </div>
                </div>
              </div>
              <p v-if="!canSend" class="chat-limit-hint">你们还没有互关：最多连发 3 条私信，等对方回复或互关后才能继续发（对方回复后又能再发 3 条）</p>
              <form class="chat-composer" @submit.prevent="send">
                <input v-model="draft" class="chat-input" type="text" maxlength="1000" :disabled="!canSend" :placeholder="canSend ? '输入私信内容，回车发送…' : '等对方回复或互关后才能继续发…'" aria-label="私信内容" />
                <button class="btn btn-primary" type="submit" :disabled="sending || !canSend || !draft.trim()">发送</button>
              </form>
            </template>
          </template>
        </main>
        <RightSidebar />
      </div>
    </div>
  `
};
