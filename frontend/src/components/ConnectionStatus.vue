<script setup lang="ts">
import { computed, onUnmounted, ref, watch } from 'vue'
import { NButton, NSpin, useMessage } from 'naive-ui'
import { storeToRefs } from 'pinia'
import { useWebSocketStore } from '@/stores/confettiStore'
import { ConnectionState } from '@/flatbuffers/messageClass'

// Connection feedback: a blocking overlay while the user can't play (reconnecting, or a state
// that needs a decision), and a snackbar for short news. Must live inside NMessageProvider.

const websocketStore = useWebSocketStore()
const { connectionStatus, reconnectCount, connectionNotices, isHosting, partyCode } =
  storeToRefs(websocketStore)
const message = useMessage()

const SNACKBAR_MS = 3000
// Offer a way out if resuming takes longer than this
const START_OVER_AFTER_MS = 10000

const showStartOver = ref(false)
let startOverTimer: ReturnType<typeof setTimeout> | undefined

watch(
  connectionStatus,
  (status) => {
    clearTimeout(startOverTimer)
    showStartOver.value = false
    if (status === 'reconnecting') {
      startOverTimer = setTimeout(() => (showStartOver.value = true), START_OVER_AFTER_MS)
    }
  },
  { immediate: true }
)
onUnmounted(() => clearTimeout(startOverTimer))

watch(reconnectCount, () => message.success('Reconnected', { duration: SNACKBAR_MS }))

watch(
  () => connectionNotices.value.length,
  () => {
    for (const notice of connectionNotices.value.splice(0)) {
      if (notice.state === ConnectionState.Disconnected) {
        message.warning(`${notice.name} lost connection`, { duration: SNACKBAR_MS })
      } else if (notice.state === ConnectionState.Reconnected) {
        message.success(`${notice.name} is back`, { duration: SNACKBAR_MS })
      } else if (notice.state === ConnectionState.Left) {
        message.info(`${notice.name} left the party`, { duration: SNACKBAR_MS })
      }
    }
  }
)

const startOverPath = computed(() =>
  isHosting.value ? '/host' : partyCode.value ? `/join?code=${partyCode.value}` : '/join'
)

const overlay = computed(() => {
  switch (connectionStatus.value) {
    case 'reconnecting':
      return { title: 'Reconnecting…', spinner: true }
    case 'expired':
      return {
        title: 'You were disconnected for too long',
        action: isHosting.value ? 'Host a new party' : 'Rejoin',
        run: () => websocketStore.leaveSession(startOverPath.value)
      }
    case 'ended':
      return {
        title: 'The party has ended',
        action: 'Back to start',
        run: () => websocketStore.leaveSession('/')
      }
    case 'superseded':
      return {
        title: 'This party was opened in another tab',
        action: 'Use this tab',
        run: () => websocketStore.resume()
      }
    default:
      return null
  }
})
</script>
<template>
  <div
    v-if="overlay"
    class="fixed inset-0 z-50 flex justify-center items-center p-4"
    style="background-color: rgb(0 0 0 / 0.4)"
  >
    <div class="fixed inset-0 backdrop-blur-xl opacity-60"></div>
    <div
      style="background-color: rgb(0 0 0 / 0.65)"
      class="relative rounded-xl flex flex-col items-center gap-6 p-6 text-center"
    >
      <n-spin v-if="overlay.spinner" size="large" />
      <span class="text-3xl sm:text-6xl text-white">{{ overlay.title }}</span>
      <n-button v-if="overlay.action" type="primary" size="large" @click="overlay.run">
        {{ overlay.action }}
      </n-button>
      <n-button
        v-if="overlay.spinner && showStartOver"
        size="large"
        ghost
        color="white"
        @click="websocketStore.leaveSession(startOverPath)"
      >
        Start over
      </n-button>
    </div>
  </div>
</template>
