<script setup lang="ts">
import { ref, watch, defineProps, toRefs } from 'vue'

const props = defineProps<{
  value: number
}>()

const fromValue = ref(0)
const { value } = toRefs(props)

const getLightClass = (index: number) => {
  if (value.value === 5) {
    return 'green-light'
  } else if (index <= value.value) {
    return 'red-light'
  } else {
    return ''
  }
}

watch(value, (newValue, oldValue) => {
  fromValue.value = oldValue
})
</script>
<template>
  <!-- Four lights in a row, each as wide as its cell: the caller sets the width -->
  <div class="lights-container grid grid-cols-4 gap-[8%] p-[4%] bg-black">
    <div v-for="index in 4" :key="index" :class="['light', getLightClass(index)]"></div>
  </div>
</template>

<style scoped>
.lights-container {
  border: 2px solid black;
  border-radius: 20px;
}

.light {
  border-radius: 50%;
  background-color: gray;
  width: 100%;
  aspect-ratio: 1;
}

.red-light {
  background-color: red;
}

.green-light {
  background-color: green;
}
</style>
