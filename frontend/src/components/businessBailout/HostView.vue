<script setup lang="ts">
import { ref, shallowRef, computed } from 'vue'
import MoneyCounter from './components/MoneyCounter.vue'
import ResultGraph from './components/ResultGraph.vue'
import Introduction from '../introduction/Introduction.vue'
import type { PointData } from 'pixi.js'
import type { MiniGamePayloadType } from '@/flatbuffers/mini-game-payload-type'
import { GameStateType } from '@/flatbuffers/game-state-type'
import { MiniGameIntroductionPayload } from '@/flatbuffers/mini-game-introduction-payload'
import {
  parseBusinessBailoutHostPayload,
  parseBusinessBailoutResultPayload,
  type BailedPlayer,
  type BusinessBailoutHostData
} from './parser'
import BusinessBailoutGameView from './BusinessBailoutGameView.vue'
import type { MinigameView } from '@/components/MinigameView'
import { readPayload } from '@/util/readPayload'

enum ViewState {
  None,
  Introduction,
  MiniGame,
  Results
}

type IntroductionData = {
  title: string
  description: string
  time_left: number
}
const intro = ref<IntroductionData>({
  title: '',
  description: '',
  time_left: 0
})

const viewState = ref<ViewState>(ViewState.None)

defineProps<{
  height: number
  width: number
}>()

const points = shallowRef<PointData[]>([])
const bailedPlayers = shallowRef<BailedPlayer[]>([])
// > 1 once every player has bailed and the backend plays out the rest of the graph faster
const speedMultiplier = ref(1)

const value = computed(() => points.value[points.value.length - 1]?.y ?? 0)

const hostData = computed<BusinessBailoutHostData>(() => ({
  points: points.value,
  bailed_players: bailedPlayers.value
}))

const createPointData = (value: number, time: number): PointData => ({ x: time, y: value })

function update(payload: MiniGamePayloadType) {
  switch (payload.gamestatetype()) {
    case GameStateType.MiniGameIntroduction: {
      viewState.value = ViewState.Introduction
      const introPayload = readPayload(payload, MiniGameIntroductionPayload)
      intro.value = {
        title: introPayload.name() || '',
        description: introPayload.instruction() || '',
        time_left: Number(introPayload.timeLeft())
      }
      break
    }
    case GameStateType.BusinessBailoutHost: {
      if (viewState.value === ViewState.Results) break
      viewState.value = ViewState.MiniGame
      const {
        value: newValue,
        bailed_players,
        time: newTime,
        speedMultiplier: newSpeedMultiplier
      } = parseBusinessBailoutHostPayload(payload)

      if (bailedPlayers.value.length != bailed_players.length) {
        bailedPlayers.value = bailed_players
      }
      speedMultiplier.value = newSpeedMultiplier

      points.value = [...points.value, createPointData(newValue, newTime)]
      break
    }
    case GameStateType.BusinessBailoutResult: {
      viewState.value = ViewState.Results

      const { submittedPlayers } = parseBusinessBailoutResultPayload(payload)

      bailedPlayers.value = submittedPlayers
      break
    }
    default:
      throw new Error(`Unknown gamestatetype: ${payload.gamestatetype()}`)
  }
}

defineExpose({
  update,
  ...(import.meta.env.DEV
    ? {
        __devUpdateHost: (
          newValue: number,
          newTime: number,
          newBailed: BailedPlayer[],
          newSpeedMultiplier = 1
        ) => {
          viewState.value = ViewState.MiniGame
          if (bailedPlayers.value.length != newBailed.length) {
            bailedPlayers.value = newBailed
          }
          speedMultiplier.value = newSpeedMultiplier
          points.value = [...points.value, createPointData(newValue, newTime)]
        },
        __devUpdateResults: (submittedPlayers: BailedPlayer[]) => {
          viewState.value = ViewState.Results
          bailedPlayers.value = submittedPlayers
        }
      }
    : {})
} satisfies MinigameView)
</script>
<template>
  <template v-if="viewState === ViewState.Introduction">
    <div class="h-full">
      <Introduction :data="intro" logoSVG="/assets/games/businessBailout/businessBailoutLogo.svg" />
    </div>
  </template>
  <template v-else-if="viewState === ViewState.MiniGame">
    <!-- container-type: size makes this game area the reference for MoneyCounter's cqw/cqh
         font size, so the counter scales with it and stays inside it on short screens -->
    <div class="relative h-full w-full overflow-hidden [container-type:size]">
      <div class="absolute inset-0">
        <BusinessBailoutGameView :host-data="hostData" />
      </div>
      <div class="pointer-events-none absolute inset-x-0 top-0 z-20 flex flex-col p-4">
        <div class="flex items-start justify-between gap-4">
          <span class="text text-3xl text-white"
            >Sell when the price is the highest!<br />
            But watch out for the big crash.</span
          >
          <span
            v-if="speedMultiplier > 1"
            class="whitespace-nowrap rounded-xl bg-black/60 px-3 py-1 text-3xl font-extrabold text-yellow-400"
          >
            ⏩ x{{ speedMultiplier }} speed
          </span>
        </div>
        <div class="flex justify-center">
          <MoneyCounter :value />
        </div>
      </div>
    </div>
  </template>
  <template v-if="viewState === ViewState.Results">
    <div class="absolute h-full w-full">
      <ResultGraph :points :bailed-players="bailedPlayers" />
    </div>
  </template>
  <template v-else> </template>
</template>
