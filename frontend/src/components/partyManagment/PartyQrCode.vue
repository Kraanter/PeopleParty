<script setup lang="ts">
import { NQrCode } from 'naive-ui'
import { useWebSocketStore } from '@/stores/confettiStore'
import { storeToRefs } from 'pinia'
import { computed } from 'vue'

const confettiStore = useWebSocketStore()
const { partyCode } = storeToRefs(confettiStore)

const partyURL = computed(() => `${window.location.origin}/join?code=${partyCode.value}`)
</script>
<template>
  <!-- Drawn at 500 px and shown at the box's size in rem, so it follows the host scale -->
  <div class="size-[15.625rem] [&_.n-qr-code]:!size-full [&_canvas]:!size-full">
    <n-qr-code :size="500" style="padding: 0" :value="partyURL" />
  </div>
</template>
