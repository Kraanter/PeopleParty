<script lang="ts" setup>
import { computed, onBeforeUnmount, onMounted, ref, toRefs } from 'vue'
import type { MemoryMixerGrid, PlayerSubmittedData } from './GridProcessor'
import { NCard } from 'naive-ui'
import PartyButton from '../PartyButton.vue'
import { useWebSocketStore } from '@/stores/confettiStore'
import { VueFlip } from 'vue-flip'

const websocketStore = useWebSocketStore()

const props = defineProps<{
  grid: MemoryMixerGrid
  isHost: boolean
  playerSubmitted: PlayerSubmittedData
  eliminatedPlayers: string[]
}>()

const { grid, isHost, playerSubmitted, eliminatedPlayers } = toRefs(props)

const isGuessPhase = computed(() => {
  return grid.value.phase == 1 ? true : false
})

// grid.grid[i] is column i (x), its cells are the rows (y): the grid fills column by column
const size = computed(() => Math.max(1, grid.value.grid.length))
const gridStyle = computed(() => ({
  gridTemplateColumns: `repeat(${size.value}, minmax(0, 1fr))`,
  gridTemplateRows: `repeat(${size.value}, minmax(0, 1fr))`
}))

// A phone's cells are sized from the space the column leaves the grid, at most 72 px
const GAP = 8
const MAX_CELL = 72
const box = ref<HTMLElement | null>(null)
const cell = ref(MAX_CELL)
const cellPx = computed(() => `${cell.value}px`)
const measure = () => {
  if (!box.value) return
  const gaps = (size.value - 1) * GAP
  const fit = Math.min(
    (box.value.clientWidth - gaps) / size.value,
    (box.value.clientHeight - gaps) / size.value
  )
  cell.value = Math.max(24, Math.min(MAX_CELL, Math.floor(fit)))
}
let observer: ResizeObserver | undefined
onMounted(() => {
  if (isHost.value || !box.value) return
  observer = new ResizeObserver(measure)
  observer.observe(box.value)
  measure()
})
onBeforeUnmount(() => observer?.disconnect())

const emit = defineEmits(['click'])
</script>

<template>
  <!-- The host: a square as big as the box allows; the guess phase shows the one symbol to find -->
  <div
    v-if="isHost"
    class="w-full h-full min-h-0 flex items-center justify-center [container-type:size]"
  >
    <div
      class="grid grid-flow-col gap-3"
      :class="isGuessPhase ? 'size-[min(60cqw,60cqh)]' : 'size-[min(100cqw,100cqh)]'"
      :style="gridStyle"
    >
      <template v-for="(column, i) in grid.grid" :key="i">
        <n-card
          v-for="(cell, j) in column"
          :key="`${i}-${j}`"
          :style="{
            width: '100%',
            height: '100%',
            backgroundImage: 'url(' + cell.icon + ')',
            backgroundPosition: 'center',
            backgroundSize: '70%',
            backgroundRepeat: 'no-repeat',
            borderRadius: isGuessPhase ? '2.5rem' : '1.25rem'
          }"
          :class="[
            cell.is_highlighted
              ? ['outline', '-outline-offset-[0.5rem]', 'outline-[0.5rem]', 'outline-green-500']
              : ''
          ]"
        >
        </n-card>
      </template>
    </div>
  </div>
  <!-- A phone: the grid of cards that flip to buttons for the guess -->
  <div v-else ref="box" class="w-full h-full min-h-0 flex items-center justify-center">
    <div class="grid grid-flow-col gap-2" :style="gridStyle">
      <template v-for="(column, i) in grid.grid" :key="i">
        <vue-flip
          v-for="(cell, j) in column"
          :key="`${i}-${j}`"
          :active-hover="false"
          v-model="isGuessPhase"
          :width="cellPx"
          :height="cellPx"
          transition="1s"
        >
          <template v-slot:front>
            <n-card
              :style="{
                width: cellPx,
                height: cellPx,
                backgroundImage: 'url(' + cell.icon + ')',
                backgroundPosition: 'center',
                backgroundSize: '70%',
                backgroundRepeat: 'no-repeat',
                borderRadius: '20px'
              }"
              :class="[
                cell.is_highlighted
                  ? ['outline', '-outline-offset-8', 'outline-8', 'outline-green-500']
                  : playerSubmitted.x == i && playerSubmitted.y == j
                    ? ['outline', '-outline-offset-8', 'outline-8', 'outline-secondary']
                    : ''
              ]"
            >
            </n-card>
          </template>
          <template v-slot:back>
            <PartyButton
              @click="emit('click', i, j)"
              :style="{ width: cellPx, height: cellPx, borderRadius: '20px' }"
              :disabled="
                (grid.maxOnCard <= cell.players_on_card &&
                  (playerSubmitted.x != i || playerSubmitted.y != j)) ||
                (playerSubmitted.playerSubmitted &&
                  (playerSubmitted.x != i || playerSubmitted.y != j)) ||
                eliminatedPlayers.includes(websocketStore.clientName)
              "
              :cndClass="[
                playerSubmitted.x == i && playerSubmitted.y == j ? 'bg-secondary' : 'bg-white',
                'text-white'
              ]"
            >
              <div v-if="playerSubmitted.x == i && playerSubmitted.y == j">
                {{ 'X' }}
              </div>
              <div v-else>
                {{ '?' }}
              </div>
            </PartyButton>
          </template>
        </vue-flip>
      </template>
    </div>
  </div>
</template>
