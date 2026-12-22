<script lang="ts" setup>
import { MiniGamePayloadType } from '@/flatbuffers/messageClass'
import {
  computed,
  defineAsyncComponent,
  ref,
  watch,
  defineProps,
  onMounted,
  onBeforeUnmount,
  shallowRef,
  toRefs
} from 'vue'
import { debounce } from '@/util/funcs'
import PeoplePartyHeader from './PeoplePartyHeader.vue'
import { useWebSocketStore } from '@/stores/confettiStore'
import type { MinigameView } from './MinigameView'

const websocketStore = useWebSocketStore()

const props = defineProps<{
  data: MiniGamePayloadType
  isHost: boolean
}>()
const { data } = toRefs(props)

const gameName = ref('')

const componentName = props.isHost ? 'Host' : 'Player'

const getComponent = (name: string) => {
  if (name === '') {
    return defineAsyncComponent(() => import('./LoadingView.vue'))
  } else {
    return defineAsyncComponent(() => import(`./${name}/${componentName}View.vue`))
  }
}

const gameViewComp = shallowRef(getComponent(gameName.value))
// LoadingView (no expose) mounts in the same slot, so update may be missing at runtime
const gameViewRef = ref<Partial<MinigameView> | null>(null)

// Test hook (docs/ui-requirements.md §5): "<camelName>/<Host|Player>" once the minigame's own view
// has mounted, so the visual suite can wait for it. The ref reaches the inner view through the async
// wrapper, and only a minigame view exposes update (LoadingView exposes nothing).
const mountedView = computed(() =>
  gameViewRef.value?.update && gameName.value ? `${gameName.value}/${componentName}` : undefined
)

const height = ref(0)
const width = ref(0)

const containerRef = ref<HTMLDivElement | null>(null)
let resizeObserver: ResizeObserver | null = null

onMounted(() => {
  const container = containerRef.value
  if (!container) return

  resizeObserver = new ResizeObserver((entries) => {
    const { width: wid, height: hei } = entries[0].contentRect
    height.value = hei
    width.value = wid
  })
  resizeObserver.observe(container)

  // Scroll the app into view once per mount — not on every resize, which would re-scroll each
  // time a mobile toolbar or on-screen keyboard changes the viewport
  container.scrollIntoView({ behavior: 'smooth' })
})

// GameManager is v-if-mounted once per round, so the observer must be disconnected here —
// a cleanup function returned from onMounted is ignored by Vue
onBeforeUnmount(() => {
  resizeObserver?.disconnect()
  resizeObserver = null
})

watch(data, (data: MiniGamePayloadType) => {
  // decide which minigame to show
  if (data instanceof MiniGamePayloadType) {
    if (gameName.value === '' || gameName.value !== data.minigame()) {
      gameName.value = data.minigame() || ''
    }

    gameViewRef.value?.update?.(data)
  }
})

watch(
  gameName,
  debounce((value: string) => {
    gameViewComp.value = getComponent(value)
  }, 500)
)
</script>
<template>
  <div class="flex flex-col h-full w-full">
    <PeoplePartyHeader v-if="isHost" />

    <div
      ref="containerRef"
      :data-view="mountedView"
      class="backdrop-blur-xl bg-opacity-50 shadow-lg rounded-xl w-full flex-1 min-h-0 overflow-hidden"
    >
      <div
        v-if="websocketStore.isPaused"
        class="fixed h-full w-full justify-center items-center z-30"
      >
        <div
          style="background-color: rgb(0 0 0 / 0.4)"
          class="fixed flex h-full w-full justify-center items-center z-30"
        >
          <div style="background-color: rgb(0 0 0 / 0.65)" class="rounded-xl">
            <span class="text-6xl text-white m-3 flex">Game is paused</span>
          </div>
        </div>
        <div class="fixed h-full w-full backdrop-blur-xl opacity-60"></div>
      </div>
      <component v-if="width && height" :is="gameViewComp" ref="gameViewRef" :height :width />
    </div>
  </div>
</template>
