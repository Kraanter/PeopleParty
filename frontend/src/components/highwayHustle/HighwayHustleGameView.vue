<script lang="ts" setup>
import { ref, watch } from 'vue'
import { Container, Graphics, Sprite, Text, TextStyle } from 'pixi.js'
import {
  useGameCanvas,
  createEntityLayer,
  useSnapshotBuffer,
  loadTexture,
  fitText
} from '@/composables/pixi'
import { useRenderedNames } from '@/composables/useRenderedNames'
import {
  getPlayerSprite,
  getPlayerSpriteDimensions,
  getObstacleSprite,
  getObstacleDimensions
} from './HighwayHustleSpriteMap'
import type {
  HighwayHustleEntity,
  HighwayHustleResultPair,
  HighwayHustleSnapshot
} from './HighwayHustleModels'

const props = defineProps<{ snapshot: HighwayHustleSnapshot }>()

// Real backend map size (HighwayHustle_Map(750, 480) — highway_hustle_mini_game.cpp:4), not the
// three mismatched guesses the pre-migration frontend used (800 Application width, 780 internal
// render-math width, 530 height). Car/obstacle sprites would stretch non-uniformly without a
// letterboxed world matching the real map.
const WORLD_WIDTH = 750
const WORLD_HEIGHT = 480
const ROAD_SPACING = 150
const VERTICAL_SPACING = 90

const nameStyle = new TextStyle({
  fontFamily: ['Helvetica', 'Arial', 'sans-serif'],
  fontSize: 18,
  fill: 'white',
  stroke: { color: 'black', width: 4 }
})
const ordinalStyle = new TextStyle({ fill: 'white', fontSize: 22 })

const pr = new Intl.PluralRules('en-US', { type: 'ordinal' })
const suffixes = new Map([
  ['one', 'st'],
  ['two', 'nd'],
  ['few', 'rd'],
  ['other', 'th']
])
const formatOrdinals = (n: number) => `${n}${suffixes.get(pr.select(n))}`

// The results screen: 12 slots inside the world, two columns of 6 by placement (1st–6th left,
// 7th–12th right), one per player: the registry caps the game at 12 and its results list only the
// players it started with. A slot is the ordinal, the name (cut to fit) and the car, inside a
// bracket at the slot's right end; everything stays inside the world with a margin.
const SLOT_MARGIN = 20
const SLOT_COLUMNS = 2
const SLOT_ROWS = 6
const SLOT_COUNT = SLOT_COLUMNS * SLOT_ROWS
const SLOT_WIDTH = (WORLD_WIDTH - SLOT_MARGIN * (SLOT_COLUMNS + 1)) / SLOT_COLUMNS
const SLOT_PITCH = (WORLD_HEIGHT - SLOT_MARGIN * 2) / SLOT_ROWS
const ORDINAL_WIDTH = 60
const CAR_SCALE = 1.5
const MAX_CAR_WIDTH = 50 * CAR_SCALE
// The right end of a slot (its bracket) and its vertical centre
const SLOTS: { left: number; right: number; y: number }[] = Array.from(
  { length: SLOT_COUNT },
  (_, i) => {
    const column = Math.floor(i / SLOT_ROWS)
    const left = SLOT_MARGIN + column * (SLOT_WIDTH + SLOT_MARGIN)
    return { left, right: left + SLOT_WIDTH, y: SLOT_MARGIN + SLOT_PITCH * ((i % SLOT_ROWS) + 0.5) }
  }
)
// A race label is cut to about two car widths
const RACE_LABEL_WIDTH = 140

interface IndexedResult extends HighwayHustleResultPair {
  index: number
}

class PlayerDisplay extends Container {
  car = new Sprite()
  explosion = new Sprite()
  nameLabel = new Text({ text: '', style: nameStyle })

  constructor() {
    super()
    this.explosion.width = 50
    this.explosion.height = 50
    this.explosion.visible = false
    this.addChild(this.car, this.explosion, this.nameLabel)
    loadTexture(this.explosion, '/assets/games/highwayHustle/explosion.png', canvas.invalidate)
  }
}

class ResultDisplay extends Container {
  car = new Sprite()
  nameLabel = new Text({ text: '', style: nameStyle })
  ordinalLabel = new Text({ text: '', style: ordinalStyle })

  constructor() {
    super()
    this.addChild(this.car, this.nameLabel, this.ordinalLabel)
  }
}

// ─── Canvas + entity layers ────────────────────────────────────────────────

const containerRef = ref<HTMLElement | null>(null)
const report = useRenderedNames(containerRef)
const roadGfx = new Graphics()

const canvas = useGameCanvas({
  container: containerRef,
  worldSize: { width: WORLD_WIDTH, height: WORLD_HEIGHT },
  backgroundColor: 0x000000,
  backgroundAlpha: 1,
  render: () => drawScene()
})
canvas.root.addChild(roadGfx)

const obstacleLayer = createEntityLayer<HighwayHustleEntity, Sprite>(canvas.root, {
  key: (entity) => entity.id,
  create: () => new Sprite(),
  update: (sprite, entity) => {
    const dims = getObstacleDimensions(entity.carType)
    loadTexture(sprite, getObstacleSprite(entity.carType), canvas.invalidate)
    sprite.width = dims.width * 1.5
    sprite.height = dims.height * 1.5
    sprite.position.set(entity.x || 0, entity.y || 0)
  }
})

const playerLayer = createEntityLayer<HighwayHustleEntity, PlayerDisplay>(canvas.root, {
  key: (entity) => entity.id,
  create: () => new PlayerDisplay(),
  update: (display, entity) => {
    const dims = getPlayerSpriteDimensions(entity.carType)
    const w = dims.width * 1.5
    const h = dims.height * 1.5
    loadTexture(display.car, getPlayerSprite(entity.carType), canvas.invalidate)
    display.car.width = w
    display.car.height = h
    display.position.set(entity.x, entity.y)
    display.explosion.visible = entity.isDead
    fitText(display.nameLabel, `${entity.id}`, RACE_LABEL_WIDTH)
    display.nameLabel.position.set(w / 2 - display.nameLabel.width / 2, -18 * 1.5)
  }
})

const resultLayer = createEntityLayer<IndexedResult, ResultDisplay>(canvas.root, {
  key: (entity) => entity.name,
  create: () => new ResultDisplay(),
  update: (display, entity) => {
    const player = props.snapshot.payload.players.find((a) => a.id === entity.name)
    const dims = getPlayerSpriteDimensions(player?.carType ?? 0)
    const w = dims.width * 1.5
    const h = dims.height * 1.5
    loadTexture(display.car, getPlayerSprite(player?.carType ?? 0), canvas.invalidate)
    display.car.width = w
    display.car.height = h

    const slot = SLOTS[entity.index]
    if (!slot) {
      display.visible = false
      return
    }
    display.visible = true

    // The car right-aligned against the bracket, the ordinal at the left, the name between them
    const carX = slot.right - 10 - w
    display.car.position.set(carX, slot.y - h / 2)

    display.ordinalLabel.text = `${formatOrdinals(entity.placement)}.`
    display.ordinalLabel.position.set(slot.left, slot.y - display.ordinalLabel.height / 2)

    const nameLeft = slot.left + ORDINAL_WIDTH
    fitText(display.nameLabel, entity.name, slot.right - 10 - MAX_CAR_WIDTH - 10 - nameLeft)
    display.nameLabel.position.set(nameLeft, slot.y - display.nameLabel.height / 2)
  }
})

const buffer = useSnapshotBuffer<HighwayHustleSnapshot>(props.snapshot, {
  invalidate: canvas.invalidate
})

// The lanes while racing; on the results, only the parking brackets (a lane mark would cross a row)
function drawRoad(distance: number, brackets: number) {
  roadGfx.clear()
  const offset = distance < 0 ? 0 : distance % ROAD_SPACING
  for (let y = 0; brackets === 0 && y <= WORLD_HEIGHT; y += VERTICAL_SPACING) {
    for (let x = -offset; x <= WORLD_WIDTH; x += ROAD_SPACING) {
      roadGfx.moveTo(x, y - 10)
      roadGfx.lineTo(x + ROAD_SPACING / 3, y - 10) // draw dash of half-spacing width
    }
  }
  for (const slot of SLOTS.slice(0, brackets)) {
    roadGfx.moveTo(slot.right, slot.y - 25)
    roadGfx.lineTo(slot.right, slot.y + 25)
    roadGfx.moveTo(slot.right, slot.y - 25)
    roadGfx.lineTo(slot.right - 20, slot.y - 25)
    roadGfx.moveTo(slot.right, slot.y + 25)
    roadGfx.lineTo(slot.right - 20, slot.y + 25)
  }
  roadGfx.stroke({ width: 3, color: 0xffffff })
}

function drawScene() {
  const { phase, payload, results } = buffer.current

  const showResults = phase === 'results' && results.results.length > 0
  const shown = results.results.slice(0, SLOT_COUNT)
  drawRoad(payload.distance, showResults ? shown.length : 0)

  if (phase === 'race' && payload.players.length > 0) {
    obstacleLayer.sync(payload.obstacles)
    playerLayer.sync(payload.players)
    resultLayer.clear()
  } else if (showResults) {
    obstacleLayer.clear()
    playerLayer.clear()
    resultLayer.sync(shown.map((entity, index) => ({ ...entity, index })))
  } else {
    obstacleLayer.clear()
    playerLayer.clear()
    resultLayer.clear()
  }

  // The test hook (spec §5, H3): the results' names drawn
  report(showResults ? shown.map((entity) => entity.name) : [])
}

watch(
  () => props.snapshot,
  (snapshot) => buffer.push(snapshot),
  { immediate: true }
)
</script>

<template>
  <div ref="containerRef" class="w-full h-full flex items-center justify-center"></div>
</template>
