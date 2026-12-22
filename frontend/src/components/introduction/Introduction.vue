<!-- eslint-disable vue/multi-word-component-names -->
<script setup lang="ts">
import { defineProps, ref, toRefs } from 'vue'
import TimeComponent from '../TimeComponent.vue'

export type IntroductionData = {
  title: string
  description: string
  time_left: number
}

const noPicture = ref(false)

function onError() {
  noPicture.value = true
}

const props = defineProps<{
  logoSVG: string
  data: IntroductionData
}>()

const { data: introduction } = toRefs(props)
</script>
<template>
  <!-- One column that fits the GameManager box: the logo takes what the timer and texts leave -->
  <div class="flex flex-col gap-4 w-full h-full min-h-0 py-4">
    <div class="w-full flex justify-center px-8 shrink-0">
      <div>
        <TimeComponent :timeLeft="introduction.time_left" />
      </div>
    </div>
    <div v-if="!noPicture" class="flex-1 min-h-0 flex justify-center">
      <img
        :src="props.logoSVG"
        alt="logo"
        class="h-full max-w-full object-contain"
        v-on:error="onError()"
      />
    </div>

    <div class="shrink-0 w-full flex flex-col justify-center px-8" :class="{ 'flex-1': noPicture }">
      <p class="text-8xl w-full text-center text-white">{{ introduction.title }}</p>
      <p class="text-4xl w-full text-center text-white">{{ introduction.description }}</p>
    </div>
  </div>
</template>
