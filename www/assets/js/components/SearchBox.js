export default {
  name: 'SearchBox',
  props: {
    modelValue: { type: String, default: '' },
    placeholder: { type: String, default: '搜索' }
  },
  emits: ['update:modelValue', 'submit'],
  setup: function (props, context) {
    return {
      onInput: function (event) { context.emit('update:modelValue', event.target.value); },
      clear: function () { context.emit('update:modelValue', ''); },
      onEnter: function () { context.emit('submit', props.modelValue); }
    };
  },
  template: `
    <label class="search-box">
      <UiIcon name="search" :size="18" />
      <input type="search" :value="modelValue" :placeholder="placeholder" :aria-label="placeholder" autocomplete="off" @input="onInput" @keyup.enter="onEnter" />
      <button v-if="modelValue" class="search-clear" type="button" aria-label="清空搜索" @click="clear">
        <UiIcon name="close" :size="14" />
      </button>
    </label>
  `
};
