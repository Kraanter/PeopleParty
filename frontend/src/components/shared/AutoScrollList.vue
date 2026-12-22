<script setup lang="ts" generic="T">
// A host list of players that nobody has to scroll (docs/ui-requirements.md §3, owner 2026-12-21):
// it holds on the first rows (holdMs), scrolls to the bottom in passMs, holds on the last rows and
// jumps back to the top. A list that fits doesn't move. The speed is capped at maxRemPerSecond: when
// one pass at that speed can't reach every row, the list shows the rows it can and a "+X more"
// pinned under it (MoreCount, data-overflow-count), which only very big parties see.
//
// The scroll area is a real scroll container (overflow-y: auto, scrollbar hidden) marked
// data-auto-scroll, so a laptop host can still scroll it by hand. Its loop runs on
// requestAnimationFrame and performance.now(), which the visual suite's fake clock drives.
// Bound it in a flex column (flex-1 min-h-0): an unbounded list just grows and never scrolls.
import { computed, nextTick, onBeforeUnmount, onMounted, ref, watch } from 'vue'
import MoreCount from '@/components/shared/MoreCount.vue'

const props = withDefaults(
  defineProps<{
    items: T[]
    itemKey: (item: T, index: number) => string | number
    // The layout of the rows, e.g. 'flex flex-col gap-2' or 'grid grid-cols-2 gap-4'
    listClass?: string
    holdMs?: number
    passMs?: number
    maxRemPerSecond?: number
  }>(),
  { listClass: 'flex flex-col gap-2', holdMs: 1000, passMs: 3000, maxRemPerSecond: 10 }
)

defineSlots<{
  item(props: { item: T; index: number }): unknown
  more?(props: { count: number }): unknown
}>()

const root = ref<HTMLElement | null>(null)
const scroller = ref<HTMLElement | null>(null)
const list = ref<HTMLElement | null>(null)

// How many items are shown; all of them unless a pass at the capped speed can't reach the last
const shown = ref(Number.POSITIVE_INFINITY)
const visible = computed(() => props.items.slice(0, shown.value))
const hidden = computed(() => Math.max(0, props.items.length - shown.value))

const px = (value: string) => Number.parseFloat(value) || 0

// The number of items one pass can reach, with every item rendered
function reachable(): number {
  const area = scroller.value
  if (!area || !root.value) return props.items.length
  const rootPx = px(getComputedStyle(document.documentElement).fontSize) || 16
  const pass = props.maxRemPerSecond * rootPx * (props.passMs / 1000)
  // In DOM order (a v-for ref array keeps no order); offsetTop is from the scroll area
  const rows = [...(list.value?.children ?? [])] as HTMLElement[]
  const bottoms = rows.map((row) => row.offsetTop + row.offsetHeight)
  const last = bottoms.length ? Math.max(...bottoms) : 0
  if (last <= area.clientHeight + pass + 1) return props.items.length
  // Cut: the "+X more" line takes about one line of the root's text under the list
  const style = getComputedStyle(root.value)
  const moreLine = (px(style.lineHeight) || px(style.fontSize) * 1.5) + 0.5 * rootPx
  const reach = area.clientHeight - moreLine + pass + 1
  let count = 0
  while (count < bottoms.length && bottoms[count] <= reach) count++
  return Math.max(1, count)
}

let measuring = false
async function measure() {
  if (measuring) return
  measuring = true
  shown.value = Number.POSITIVE_INFINITY
  await nextTick()
  const count = reachable()
  shown.value = count >= props.items.length ? Number.POSITIVE_INFINITY : count
  measuring = false
  await nextTick()
  run()
}

watch(() => props.items, measure, { flush: 'post' })

// The cycle: hold at the top, scroll down over passMs, hold at the bottom, jump back. It runs only
// while the list overflows: a list that fits costs nothing per frame
let phase: 'top' | 'down' | 'bottom' = 'top'
let phaseStart = 0
let frame = 0
const overflowOf = (area: HTMLElement) => area.scrollHeight - area.clientHeight
function run() {
  if (frame || !scroller.value || overflowOf(scroller.value) <= 1) return
  phase = 'top'
  phaseStart = performance.now()
  frame = requestAnimationFrame(tick)
}
function tick() {
  frame = 0
  const area = scroller.value
  if (!area) return
  const overflow = overflowOf(area)
  if (overflow <= 1) {
    area.scrollTop = 0
    return
  }
  const now = performance.now()
  const elapsed = now - phaseStart
  if (phase === 'top') {
    area.scrollTop = 0
    if (elapsed >= props.holdMs) {
      phase = 'down'
      phaseStart = now
    }
  } else if (phase === 'down') {
    area.scrollTop = overflow * Math.min(1, elapsed / props.passMs)
    if (elapsed >= props.passMs) {
      phase = 'bottom'
      phaseStart = now
    }
  } else if (elapsed >= props.holdMs) {
    area.scrollTop = 0
    phase = 'top'
    phaseStart = now
  }
  frame = requestAnimationFrame(tick)
}

// The root's size comes from its parent (flex-1 min-h-0, or a max-height it fills either way when
// rows are cut), not from the cut, so measuring on its resize can't loop. The rows' own size
// (a row that grows) only (re)starts the cycle
let observer: ResizeObserver | undefined
let rowsObserver: ResizeObserver | undefined
onMounted(() => {
  observer = new ResizeObserver(() => measure())
  if (root.value) observer.observe(root.value)
  rowsObserver = new ResizeObserver(() => run())
  if (list.value) rowsObserver.observe(list.value)
  measure()
})
onBeforeUnmount(() => {
  cancelAnimationFrame(frame)
  frame = 0
  observer?.disconnect()
  rowsObserver?.disconnect()
})
</script>
<template>
  <div ref="root" class="flex flex-col min-h-0">
    <div
      ref="scroller"
      data-auto-scroll
      class="relative flex-1 min-h-0 overflow-y-auto [scrollbar-width:none] [&::-webkit-scrollbar]:hidden"
    >
      <div ref="list" :class="listClass">
        <div v-for="(item, index) in visible" :key="itemKey(item, index)" class="min-w-0">
          <slot name="item" :item="item" :index="index" />
        </div>
      </div>
    </div>
    <div v-if="hidden > 0" class="shrink-0 pt-2 text-center">
      <MoreCount :count="hidden">
        <slot name="more" :count="hidden">+{{ hidden }} more</slot>
      </MoreCount>
    </div>
  </div>
</template>
