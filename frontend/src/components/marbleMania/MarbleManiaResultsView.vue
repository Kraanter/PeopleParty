<script lang="ts" setup>
import { ref, watch } from 'vue'
import { Graphics, Text, TextStyle } from 'pixi.js'
import { useGameCanvas, fitText } from '@/composables/pixi'
import { useRenderedNames } from '@/composables/useRenderedNames'
import type { MarbleManiaResult } from './MarbleManiaModels'

const props = defineProps<{
  results: MarbleManiaResult | null
  getPlayerColor: (playerId: string) => number
}>()

const VIEWPORT_WIDTH = 800
const VIEWPORT_HEIGHT = 600

const nameStyle = new TextStyle({
  fontFamily: ['Helvetica', 'Arial', 'sans-serif'],
  fontSize: 24,
  fill: 'white',
  stroke: { color: 'black', width: 3 }
})
const nameStyleUnfinished = new TextStyle({ ...nameStyle, fill: 'gray' })
const timeStyle = new TextStyle({
  fontFamily: ['Helvetica', 'Arial', 'sans-serif'],
  fontSize: 16,
  fill: 'lightblue',
  stroke: { color: 'black', width: 2 }
})
const dnfStyle = new TextStyle({ ...timeStyle, fill: 'red' })

const pr = new Intl.PluralRules('en-US', { type: 'ordinal' })
const suffixes = new Map([
  ['one', 'st'],
  ['two', 'nd'],
  ['few', 'rd'],
  ['other', 'th']
])
const formatOrdinals = (n: number) => `${n}${suffixes.get(pr.select(n))}`

function darken(color: number): number {
  return (
    Math.floor((color & 0xff) * 0.6) |
    (Math.floor(((color >> 8) & 0xff) * 0.6) << 8) |
    (Math.floor(((color >> 16) & 0xff) * 0.6) << 16)
  )
}

function lighten(color: number): number {
  return (
    Math.min(255, Math.floor((color & 0xff) * 1.3)) |
    (Math.min(255, Math.floor(((color >> 8) & 0xff) * 1.3)) << 8) |
    (Math.min(255, Math.floor(((color >> 16) & 0xff) * 1.3)) << 16)
  )
}

const containerRef = ref<HTMLElement | null>(null)
const report = useRenderedNames(containerRef)

// Fully static — built once when results arrive, never redrawn afterward.
const canvas = useGameCanvas({
  container: containerRef,
  worldSize: { width: VIEWPORT_WIDTH, height: VIEWPORT_HEIGHT },
  backgroundColor: 0x000000,
  render: () => {}
})

// One column up to 8 players, else two columns of up to 8. A row is the ordinal, the marble, the
// name (cut to fit) and the time, right-aligned. Past 16, a "+M more" under the columns.
const MAX_ROWS = 8
const MARGIN = 20
const TIME_WIDTH = 110

function buildScene(result: MarbleManiaResult) {
  const bg = new Graphics()
  bg.rect(0, 0, VIEWPORT_WIDTH, VIEWPORT_HEIGHT).fill({ color: 0x1a1a1a, alpha: 0.8 }).stroke({
    width: 2,
    color: 0x333333
  })
  canvas.root.addChild(bg)

  const all = result.results
  const columns = all.length <= MAX_ROWS ? 1 : 2
  const shown = all.slice(0, MAX_ROWS * columns)
  const hidden = all.length - shown.length
  const rows = Math.min(MAX_ROWS, Math.ceil(shown.length / columns))
  const pitch = Math.min(60, (VIEWPORT_HEIGHT - 80) / Math.max(1, rows))
  const columnWidth =
    columns === 1 ? VIEWPORT_WIDTH * 0.75 : (VIEWPORT_WIDTH - MARGIN * 3) / columns

  shown.forEach((r, idx) => {
    const column = Math.floor(idx / rows)
    const left =
      columns === 1 ? (VIEWPORT_WIDTH - columnWidth) / 2 : MARGIN + column * (columnWidth + MARGIN)
    const right = left + columnWidth
    const y = 40 + pitch * ((idx % rows) + 0.5)

    const ordinal = new Text({ text: `${formatOrdinals(r.placement)}.`, style: timeStyle })
    ordinal.anchor.set(0, 0.5)
    ordinal.position.set(left, y)
    canvas.root.addChild(ordinal)

    const marbleRadius = 16
    const marbleX = left + 55 + marbleRadius
    const color = props.getPlayerColor(r.name)
    const marbleGfx = new Graphics()
    marbleGfx
      .circle(marbleX, y, marbleRadius)
      .fill(color)
      .stroke({ width: 2, color: darken(color) })
    marbleGfx
      .circle(marbleX - marbleRadius * 0.3, y - marbleRadius * 0.3, marbleRadius * 0.3)
      .fill({ color: lighten(color), alpha: 0.6 })
    canvas.root.addChild(marbleGfx)

    const nameLeft = marbleX + marbleRadius + 12
    const nameText = new Text({ text: '', style: r.has_finished ? nameStyle : nameStyleUnfinished })
    fitText(nameText, r.name, right - TIME_WIDTH - 10 - nameLeft)
    nameText.anchor.set(0, 0.5)
    nameText.position.set(nameLeft, y)
    canvas.root.addChild(nameText)

    const timeText = new Text({
      text: r.has_finished ? `${r.time_to_finish.toFixed(2)}s` : 'Did not finish',
      style: r.has_finished ? timeStyle : dnfStyle
    })
    timeText.anchor.set(1, 0.5)
    timeText.position.set(right, y)
    canvas.root.addChild(timeText)
  })

  if (hidden > 0) {
    const more = new Text({ text: `+${hidden} more`, style: nameStyle })
    more.anchor.set(0.5, 0.5)
    more.position.set(VIEWPORT_WIDTH / 2, VIEWPORT_HEIGHT - 20)
    canvas.root.addChild(more)
  }

  canvas.invalidate()
  // The test hook (spec §5, H3): every name drawn, and the players counted by "+M more"
  report(
    shown.map((r) => r.name),
    hidden
  )
}

// A reactive prop, not a push()-via-ref call — results are sent exactly once, with no retry
// cadence to self-correct a dropped call the way high-frequency snapshots do.
watch(
  () => props.results,
  (result) => {
    if (result) buildScene(result)
  },
  { immediate: true }
)
</script>

<template>
  <div class="flex flex-col h-full w-full items-center">
    <div class="text-4xl m-6 text-white shrink-0">Marble Mania Results</div>
    <div class="relative flex-1 w-full min-h-0">
      <div class="absolute top-0 left-0 w-full h-full bg-black"></div>
      <div
        ref="containerRef"
        class="relative w-full h-full flex items-center justify-center overflow-hidden"
      ></div>
    </div>
  </div>
</template>
