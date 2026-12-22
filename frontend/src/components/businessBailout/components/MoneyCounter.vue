<script setup lang="ts">
import { NNumberAnimation } from 'naive-ui'
import { ref, watch, toRefs } from 'vue'

const props = defineProps<{
  value: number
  // Fill a card of its own (a phone) instead of sitting in the host's game area
  fill?: boolean
}>()

const fromValue = ref(0)
const { value } = toRefs(props)

watch(value, (newValue, oldValue) => {
  fromValue.value = oldValue
})
</script>
<template>
  <!-- cqw/cqh: sized against the host's game-area container (container-type: size), so it
       shrinks with the game area's height too instead of only following the viewport width -->
  <div
    class="z-20 text-green-600 font-extrabold font-mono whitespace-nowrap"
    :class="props.fill ? 'text-[length:min(14cqw,40cqh)]' : 'text-[length:min(10cqw,16cqh)]'"
  >
    €
    <n-number-animation show-separator :active="true" :from="fromValue" :to="value" />
  </div>
</template>
