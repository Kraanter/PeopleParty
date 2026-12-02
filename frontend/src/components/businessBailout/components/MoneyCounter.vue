<script setup lang="ts">
import { NNumberAnimation } from 'naive-ui'
import { ref, watch, defineProps, toRefs } from 'vue'

const props = defineProps<{
  value: number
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
  <div class="text-[length:min(10cqw,16cqh)] z-20 text-green-600 font-extrabold font-mono">
    €
    <n-number-animation show-separator :active="true" :from="fromValue" :to="value" />
  </div>
</template>
