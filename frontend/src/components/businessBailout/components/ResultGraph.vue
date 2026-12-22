<script setup lang="ts">
import { computed, ref } from 'vue'
import { Graphics, Sprite, Text, type PointData } from 'pixi.js'
import { useGameCanvas, loadTexture, fitText } from '@/composables/pixi'
import { useRenderedNames } from '@/composables/useRenderedNames'
import { useColorStore } from '@/stores/colorStore'
import { lerp, unLerp } from '@/util/funcs'
import { deCasteljau } from '../spline'
import type { BailedPlayer } from '../parser'

const props = defineProps<{
  points: PointData[]
  bailedPlayers: BailedPlayer[]
}>()

const colorStore = useColorStore()

// Same two-independent-axes chart as the live view — no aspect ratio to preserve, so this
// deliberately omits worldSize/size and trusts the container's own measured box.
const xMargin = 10
const ROCKET_SIZE = 75
const ROCKET_TEXTURE = '/assets/games/businessBailout/rocket.svg'

// points/bailedPlayers are set once when the Results screen mounts and never change again
// (HostView freezes `points` the moment it flips to the Results state) — no snapshot buffer
// needed, drawScene() can just read the props directly.

// The replay: a 7 s pan along the curve, then a 0.6 s zoom out to the whole curve, so every label is
// on screen for the rest of the 10 s result screen. Driven by per-frame dt off the shared rAF loop.
const PAN_MS = 7 * 1000
const ZOOM_MS = 600
let elapsed = 0

const containerRef = ref<HTMLElement | null>(null)
const report = useRenderedNames(containerRef)
const gfx = new Graphics()

const canvas = useGameCanvas({
  container: containerRef,
  render: () => drawScene()
})
canvas.root.addChild(gfx)

const rocket = new Sprite()
rocket.anchor.set(0.5, 0)
rocket.width = ROCKET_SIZE
rocket.height = ROCKET_SIZE * 2
rocket.rotation = Math.PI
canvas.root.addChild(rocket)
loadTexture(rocket, ROCKET_TEXTURE, canvas.invalidate)

const endTime = computed(() => props.points[props.points.length - 1].x)
const maxValue = computed(() => Math.max(...props.points.map((point) => point.y)))
const xWidth = computed(() => canvas.width.value - xMargin * 2)
const yHeight = computed(() => canvas.height.value - 10)

// The players who sold, in the order they sold; the rest (value 0) kept their shares to the crash.
// A sale at price 0 lands with the rest: docs/known-bugs.md, business_bailout "a sale at price 0 ..."
const sellers = computed(() =>
  props.bailedPlayers.filter((player) => player.value > 0).sort((a, b) => a.time - b.time)
)
const holders = computed(() => props.bailedPlayers.filter((player) => player.value <= 0))

// The data window on screen
interface View {
  x0: number
  x1: number
  y0: number
  y1: number
}

function panView(ms: number): View {
  const percent = unLerp(-(PAN_MS / 5), PAN_MS, Math.min(ms, PAN_MS))
  const focusPointIndex = percent * (props.points.length - 1)
  const controlPoints = props.points.slice(
    Math.max(0, Math.floor(focusPointIndex) - 25),
    Math.min(props.points.length, Math.floor(focusPointIndex) + 25)
  )
  const focus = deCasteljau(controlPoints, percent)
  const halfWidth = (endTime.value / 10) * 2
  const halfHeight = (maxValue.value / 10) * 2
  return {
    x0: focus.x - halfWidth,
    x1: focus.x + halfWidth,
    y0: focus.y - halfHeight,
    y1: focus.y + halfHeight
  }
}

// The whole curve, with room above the peak and under zero for the labels
function fullView(): View {
  return { x0: 0, x1: endTime.value, y0: -maxValue.value * 0.12, y1: maxValue.value * 1.15 }
}

function currentView(): View {
  if (elapsed <= PAN_MS) return panView(elapsed)
  const t = Math.min(1, (elapsed - PAN_MS) / ZOOM_MS)
  const eased = 1 - (1 - t) ** 3
  const from = panView(PAN_MS)
  const to = fullView()
  return {
    x0: lerp(from.x0, to.x0, eased),
    x1: lerp(from.x1, to.x1, eased),
    y0: lerp(from.y0, to.y0, eased),
    y1: lerp(from.y1, to.y1, eased)
  }
}

function toScreen(point: PointData, view: View): [number, number] {
  const x = unLerp(view.x0, view.x1, point.x) * xWidth.value + xMargin
  const y = unLerp(view.y0, view.y1, point.y) * yHeight.value
  return [x, yHeight.value - y]
}

// One label per player: anchored to a point of the curve (a sale, or the crash for the holders) and
// drawn at a fixed pixel offset from it. The offsets are laid out once per canvas size, in the whole
// curve's view, where the labels are closest together: sold labels go above or below their point,
// further out while they would overlap one already placed, so players who sold at nearly the same
// time don't cover each other. Names are cut to a seventh of the width (fitText).
interface Label {
  name: string
  text: Text
  anchor: PointData
  dx: number
  dy: number
  leader: boolean
}

const labelLayer = new Graphics()
canvas.root.addChild(labelLayer)
const texts = new Map<string, Text>()
const holdersTitle = new Text({ text: "Didn't sell", style: { fill: 0xffd166 } })
holdersTitle.anchor.set(0.5)
canvas.root.addChild(holdersTitle)
let labels: Label[] = []
let titleOffset = { dx: 0, dy: 0 }
let laidOutFor = ''

function textFor(name: string, fontSize: number, maxWidth: number): Text {
  let text = texts.get(name)
  if (!text) {
    text = new Text({ text: '', style: { fill: 0xffffff, fontWeight: 'bold' } })
    text.anchor.set(0.5)
    texts.set(name, text)
    canvas.root.addChild(text)
  }
  text.style.fontSize = fontSize
  text.style.stroke = { color: 0x000000, width: Math.max(3, fontSize / 6) }
  fitText(text, name, maxWidth)
  return text
}

interface Box {
  left: number
  top: number
  right: number
  bottom: number
}
const overlapArea = (a: Box, b: Box) =>
  Math.max(0, Math.min(a.right, b.right) - Math.max(a.left, b.left)) *
  Math.max(0, Math.min(a.bottom, b.bottom) - Math.max(a.top, b.top))

function layout() {
  const width = canvas.width.value
  const height = canvas.height.value
  const names = props.bailedPlayers.map((player) => player.name)
  const key = `${width}x${height}|${names.join('\n')}`
  if (key === laidOutFor) return
  laidOutFor = key

  for (const [name, text] of texts) {
    if (names.includes(name)) continue
    text.destroy()
    texts.delete(name)
  }

  const fontSize = Math.max(16, height / 30)
  const maxWidth = width * 0.14
  const gap = 4
  const view = fullView()
  const placed: Box[] = []
  labels = []
  const inside = (cx: number, cy: number, w: number, h: number): [number, number] => [
    Math.min(Math.max(cx, w / 2 + gap), width - w / 2 - gap),
    Math.min(Math.max(cy, h / 2 + gap), height - h / 2 - gap)
  ]
  const boxOf = (cx: number, cy: number, w: number, h: number): Box => ({
    left: cx - w / 2 - gap,
    top: cy - h / 2 - gap,
    right: cx + w / 2 + gap,
    bottom: cy + h / 2 + gap
  })

  // The holders: a stack ending at the crash, left of the rocket, under a title
  const crash: PointData = { x: endTime.value, y: 0 }
  const [crashX, crashY] = toScreen(crash, view)
  holdersTitle.visible = holders.value.length > 0
  holdersTitle.style.fontSize = fontSize
  const lineHeight = fontSize * 1.3
  const stackRight = crashX - ROCKET_SIZE / 2 - gap
  holders.value.forEach((player, index) => {
    const text = textFor(player.name, fontSize, maxWidth)
    const [cx, cy] = inside(
      stackRight - text.width / 2,
      crashY - (holders.value.length - index) * lineHeight,
      text.width,
      text.height
    )
    placed.push(boxOf(cx, cy, text.width, text.height))
    labels.push({
      name: player.name,
      text,
      anchor: crash,
      dx: cx - crashX,
      dy: cy - crashY,
      leader: false
    })
  })
  if (holders.value.length > 0) {
    const first = labels[0]
    const [cx, cy] = inside(
      stackRight - holdersTitle.width / 2,
      crashY + first.dy - lineHeight,
      holdersTitle.width,
      holdersTitle.height
    )
    titleOffset = { dx: cx - crashX, dy: cy - crashY }
    placed.push(boxOf(cx, cy, holdersTitle.width, holdersTitle.height))
  }

  // The sellers: above, below, then further out (12 levels each way), straight over the point or
  // shifted a label's width aside, at the first spot that is free. Sellers who sold close together
  // (a crowd's first seconds) fan out with leader lines; when nothing is free, the spot that
  // overlaps least
  const step = fontSize * 1.4
  const levels = Array.from({ length: 12 }, (_, i) => [-(i + 1), i + 1]).flat()
  for (const player of sellers.value) {
    const text = textFor(player.name, fontSize, maxWidth)
    const anchor = { x: player.time, y: player.value }
    const [ax, ay] = toScreen(anchor, view)
    const shifts = [0, text.width * 0.6 + gap, -(text.width * 0.6 + gap)]
    let best: { cx: number; cy: number; level: number; cost: number } | null = null
    search: for (const level of levels) {
      for (const shift of shifts) {
        const [cx, cy] = inside(ax + shift, ay + level * step, text.width, text.height)
        const box = boxOf(cx, cy, text.width, text.height)
        const cost = placed.reduce((sum, other) => sum + overlapArea(box, other), 0)
        if (!best || cost < best.cost) best = { cx, cy, level, cost }
        if (cost === 0) break search
      }
    }
    if (!best) continue
    placed.push(boxOf(best.cx, best.cy, text.width, text.height))
    labels.push({
      name: player.name,
      text,
      anchor,
      dx: best.cx - ax,
      dy: best.cy - ay,
      leader: Math.abs(best.level) > 1 || Math.abs(best.cx - ax) > text.width / 2
    })
  }
}

function drawScene() {
  if (props.points.length === 0 || canvas.width.value <= 0) return
  layout()
  const view = currentView()

  gfx.clear()
  gfx.moveTo(...toScreen(props.points[0], view))
  for (const point of props.points) gfx.lineTo(...toScreen(point, view))
  gfx.stroke({ width: 10, color: colorStore.colorPalette.primary.base.number })

  if (sellers.value.length > 0) {
    for (const seller of sellers.value) {
      const [x, y] = toScreen({ x: seller.time, y: seller.value }, view)
      gfx.circle(x, y, 15)
    }
    gfx.fill({ color: 0xff0000 })
    gfx.stroke({ width: 4, color: 0xff0000 })
  }

  // The labels follow their anchors; a label moved away from its sale gets a thin leader line
  labelLayer.clear()
  const width = canvas.width.value
  const height = canvas.height.value
  const shown: string[] = []
  for (const label of labels) {
    const [ax, ay] = toScreen(label.anchor, view)
    const x = ax + label.dx
    const y = ay + label.dy
    label.text.position.set(x, y)
    if (label.leader) {
      const edge = label.dy < 0 ? y + label.text.height / 2 : y - label.text.height / 2
      labelLayer.moveTo(ax, ay).lineTo(x, edge)
    }
    const halfW = label.text.width / 2
    const halfH = label.text.height / 2
    if (x - halfW >= 0 && x + halfW <= width && y - halfH >= 0 && y + halfH <= height) {
      shown.push(label.name)
    }
  }
  labelLayer.stroke({ width: 2, color: 0xffffff, alpha: 0.6 })

  const [crashX, crashY] = toScreen({ x: endTime.value, y: 0 }, view)
  holdersTitle.position.set(crashX + titleOffset.dx, crashY + titleOffset.dy)

  const [rx, ry] = toScreen(props.points[props.points.length - 1], view)
  rocket.position.set(rx, ry)

  // The test hook (spec §5, H3): the names whose label is whole on the canvas now. The container is
  // marked data-auto-scroll: the replay brings every label on screen before the screen changes
  report(shown)
}

canvas.startAnimating(({ dt }) => {
  elapsed = Math.min(elapsed + dt, PAN_MS + ZOOM_MS)
  if (elapsed >= PAN_MS + ZOOM_MS) canvas.stopAnimating()
})
</script>

<template>
  <div ref="containerRef" class="w-full h-full" data-auto-scroll></div>
</template>
