<script lang="ts" setup>
import { ref } from 'vue'
import { type IntroductionData } from '@/components/introduction/Introduction.vue'
import Introduction from '@/components/introduction/Introduction.vue'
import {
  GameStateType,
  MiniGameIntroductionPayload,
  type MiniGamePayloadType
} from '@/flatbuffers/messageClass'
import {
  type RightOnTimeData,
  type RightOnTimeResultPair,
  type RightOnTimeRoundResults,
  type RightOnTimeResults
} from './RightOnTimeModels'
import { NCard } from 'naive-ui'
import AutoScrollList from '@/components/shared/AutoScrollList.vue'
import PlayerName from '@/components/shared/PlayerName.vue'
import {
  parseRightOnTimePayload,
  parseRightOnTimeResults,
  parseRightOnTimeRoundResults
} from './RightOnTimeProcessor'
import FlipClock from './components/FlipClock.vue'
import type { MinigameView } from '@/components/MinigameView'
import { readPayload } from '@/util/readPayload'

defineProps<{
  width: number
  height: number
}>()

enum ViewState {
  None,
  Introduction,
  MiniGame,
  RoundResults,
  Results
}

const viewState = ref<ViewState>(ViewState.None)

// introduction
const intro = ref<IntroductionData>({
  title: '',
  description: '',
  time_left: 0
})

const payloadData = ref<RightOnTimeData>({
  round: 0,
  target: 0,
  time: 0,
  fade_out: false,
  submitted: []
})

// round results
const roundResultsData = ref<RightOnTimeRoundResults>({
  round: 0,
  target: 0,
  results: []
})

// final results
const resultsData = ref<RightOnTimeResults>({
  results: []
})
// Rank, name, the three rounds and the total: one template for the header and every row
const resultColumns = { gridTemplateColumns: '4rem minmax(0, 1fr) repeat(4, 10rem)' }
const roundDiff = (player: RightOnTimeResultPair, round: number) =>
  (
    [player.round_one_diff, player.round_two_diff, player.round_three_diff][round - 1] / 1000
  ).toFixed(1)

const update = (data: MiniGamePayloadType) => {
  switch (data.gamestatetype()) {
    case GameStateType.RightOnTime: {
      viewState.value = ViewState.MiniGame

      payloadData.value = parseRightOnTimePayload(data)
      break
    }
    case GameStateType.RightOnTimeRoundResult: {
      viewState.value = ViewState.RoundResults

      roundResultsData.value = parseRightOnTimeRoundResults(data)
      break
    }
    case GameStateType.RightOnTimeResult: {
      viewState.value = ViewState.Results

      resultsData.value = parseRightOnTimeResults(data)
      break
    }
    case GameStateType.MiniGameIntroduction: {
      viewState.value = ViewState.Introduction
      const introPayload = readPayload(data, MiniGameIntroductionPayload)
      intro.value = {
        title: introPayload.name() || '',
        description: introPayload.instruction() || '',
        time_left: Number(introPayload.timeLeft())
      }
      break
    }
  }
}

defineExpose({
  update
} satisfies MinigameView)
</script>
<template>
  <div class="h-full min-h-0">
    <div v-if="viewState == ViewState.Introduction" class="h-full">
      <Introduction :data="intro" logoSVG="/assets/games/rightOnTime/rightOnTimeLogo.svg" />
    </div>
    <div
      v-else-if="viewState == ViewState.MiniGame"
      class="h-full min-h-0 flex flex-col items-center gap-8 py-8"
    >
      <div class="shrink-0 w-full grid grid-cols-2 items-baseline">
        <p class="text-center whitespace-nowrap">
          <span class="text-6xl mr-6">Current round:</span>
          <span class="text-primary text-9xl">{{ payloadData.round }}</span>
        </p>
        <p class="text-center whitespace-nowrap">
          <span class="text-6xl mr-6">Target:</span>
          <span class="text-primary text-9xl">{{ (payloadData.target / 1000).toFixed(0) }}s</span>
        </p>
      </div>
      <div class="flex-1 min-h-0 flex items-center justify-center">
        <flip-clock
          :number="Number((payloadData.time / 1000).toFixed(0))"
          :class="{ 'fade-out-button': payloadData.fade_out }"
        />
      </div>
      <p class="shrink-0 text-white text-6xl text-center">
        Watch out! The clock can disappear anytime.
      </p>
    </div>
    <div
      v-else-if="viewState == ViewState.RoundResults"
      class="h-full min-h-0 flex flex-col gap-4 py-4"
    >
      <div class="shrink-0 w-full grid grid-cols-2 items-baseline">
        <p class="text-center whitespace-nowrap">
          <span class="text-6xl mr-6">Current round:</span>
          <span class="text-primary text-9xl">{{ payloadData.round }}</span>
        </p>
        <p class="text-center whitespace-nowrap">
          <span class="text-6xl mr-6">Target:</span>
          <span class="text-primary text-9xl">{{ (payloadData.target / 1000).toFixed(0) }}s</span>
        </p>
      </div>
      <p class="shrink-0 text-4xl w-full text-center text-white">Round results:</p>
      <AutoScrollList
        class="flex-1 w-4/5 mx-auto text-2xl"
        :items="roundResultsData.results"
        :item-key="(player) => player.player"
        list-class="flex flex-col gap-2 py-2"
      >
        <template #item="{ item: player }">
          <n-card size="small">
            <div class="w-full flex items-center gap-4 text-2xl px-1 min-w-0">
              <span class="w-16 shrink-0 whitespace-nowrap">{{ player.rank }}.</span>
              <PlayerName :name="player.player" class="flex-1 font-bold" />
              <span v-if="player.diff == roundResultsData.target" class="shrink-0 whitespace-nowrap"
                >Not pressed (+<span class="font-bold">{{ roundResultsData.target / 1000 }}</span
                >s)</span
              >
              <span v-else class="shrink-0 whitespace-nowrap"
                >difference: <span class="font-bold">{{ (player.diff / 1000).toFixed(1) }}</span
                >s</span
              >
            </div>
          </n-card>
        </template>
      </AutoScrollList>
    </div>
    <div v-else-if="viewState == ViewState.Results" class="h-full min-h-0 flex flex-col gap-4 py-4">
      <p class="shrink-0 text-4xl w-full text-center text-white">Minigame results:</p>
      <!-- The header and the rows share one column template, so their columns line up -->
      <n-card size="small" class="shrink-0 w-4/5 mx-auto">
        <div class="grid items-center gap-4 text-2xl px-1" :style="resultColumns">
          <span></span>
          <span>Name</span>
          <span class="whitespace-nowrap">Round 1</span>
          <span class="whitespace-nowrap">Round 2</span>
          <span class="whitespace-nowrap">Round 3</span>
          <span class="font-bold">Total</span>
        </div>
      </n-card>
      <AutoScrollList
        class="flex-1 w-4/5 mx-auto text-2xl"
        :items="resultsData.results"
        :item-key="(player) => player.name"
        list-class="flex flex-col gap-2 py-2"
      >
        <template #item="{ item: player }">
          <n-card size="small">
            <div class="grid items-center gap-4 text-2xl px-1" :style="resultColumns">
              <span class="whitespace-nowrap">{{ player.rank }}.</span>
              <PlayerName :name="player.name" class="font-bold" />
              <span v-for="round in 3" :key="round" class="whitespace-nowrap">{{
                player.missed[round - 1] ? 'Not pressed' : `${roundDiff(player, round)}s`
              }}</span>
              <span class="font-bold whitespace-nowrap"
                >{{ (player.total_diff / 1000).toFixed(1) }}s</span
              >
            </div>
          </n-card>
        </template>
      </AutoScrollList>
    </div>
  </div>
</template>

<style scoped>
@keyframes fade-out {
  from {
    opacity: 100%;
  }
  to {
    opacity: 0%;
  }
}

.fade-out-button {
  animation: fade-out 3s forwards;
}
</style>
