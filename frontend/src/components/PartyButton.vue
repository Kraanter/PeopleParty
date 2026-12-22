<script setup lang="ts">
const props = defineProps<{
  disabled?: boolean
  btnClass?: string
  cndClass?: any // conditional class like normal :class behavior
}>()

const emit = defineEmits<{
  click: []
  // The moment the finger or mouse goes down (pointerdown), not on release: for a button whose
  // timing counts, as launch_party's Launch!. A click adds the time the press is held.
  press: []
}>()

const handleClick = () => {
  if (props.disabled) return
  emit('click')
}

const handlePress = () => {
  if (props.disabled) return
  emit('press')
}
</script>
<template>
  <div
    @click="handleClick"
    @pointerdown="handlePress"
    class="button-wrapper cursor-pointer h-full w-full"
  >
    <!-- style="margin-top: -0.5rem; padding-top: 0.5rem;" -->

    <button
      :disabled="disabled"
      :class="[btnClass, cndClass]"
      class="bg-primary text-4xl text-white font-bold rounded-2xl w-full h-full disabled:bg-slate-400"
      style="pointer-events: auto"
    >
      <slot></slot>
    </button>
  </div>
</template>
