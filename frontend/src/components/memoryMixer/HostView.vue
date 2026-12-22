<script lang="ts" setup>
import { computed, ref } from 'vue'
import TimeComponent from '../TimeComponent.vue'
import { type IntroductionData } from '@/components/introduction/Introduction.vue'
import {
  GameStateType,
  MemoryMixerGridPayload,
  MemoryMixerResultPayload,
  MemoryMixerRoundResultPayload,
  MiniGameIntroductionPayload,
  type MiniGamePayloadType
} from '@/flatbuffers/messageClass'
import Introduction from '@/components/introduction/Introduction.vue'
import GridView from './GridView.vue'
import {
  processGrid,
  processMiniGameResult,
  processRoundResult,
  type MemoryMixerGrid,
  type MiniGameResult,
  type RoundResult
} from './GridProcessor'
import { NCard } from 'naive-ui'
import AutoScrollList from '@/components/shared/AutoScrollList.vue'
import MoreCount from '@/components/shared/MoreCount.vue'
import PlayerName from '@/components/shared/PlayerName.vue'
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

const grid = ref<MemoryMixerGrid>({
  timeLeft: 0,
  maxOnCard: -1,
  phase: -1,
  round: -1,
  active_players: -1,
  submittedNames: [],
  grid: []
})

//round result
const roundResult = ref<RoundResult>({
  round: -1,
  correctNames: [],
  wrongNames: []
})
const eliminatedPlayers = ref<string[]>([])

// introduction
const intro = ref<IntroductionData>({
  title: '',
  description: '',
  time_left: 0
})

// The players still choosing during the guess (the list shows only those who picked)
const stillChoosing = computed(() =>
  Math.max(0, grid.value.active_players - grid.value.submittedNames.length)
)
// The round result lists every player who was in the round: the backend puts those who picked
// nothing in wrong_names
const resultRows = computed(() => [
  ...roundResult.value.correctNames.map((name) => ({ name, correct: true })),
  ...roundResult.value.wrongNames.map((name) => ({ name, correct: false }))
])

// minigame result
const miniGameResult = ref<MiniGameResult>({
  round: -1,
  results: []
})

const update = (data: MiniGamePayloadType) => {
  switch (data.gamestatetype()) {
    case GameStateType.MemoryMixerGrid: {
      viewState.value = ViewState.MiniGame
      const hostEntitiesPayload = readPayload(data, MemoryMixerGridPayload)

      grid.value = processGrid(hostEntitiesPayload)
      break
    }
    case GameStateType.MemoryMixerRoundResult: {
      viewState.value = ViewState.RoundResults
      const roundResultPayload = readPayload(data, MemoryMixerRoundResultPayload)

      roundResult.value = processRoundResult(roundResultPayload)

      eliminatedPlayers.value.push(...roundResult.value.wrongNames)

      break
    }
    case GameStateType.MemoryMixerResult: {
      viewState.value = ViewState.Results
      const miniGameResultPayload = readPayload(data, MemoryMixerResultPayload)

      miniGameResult.value = processMiniGameResult(miniGameResultPayload)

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
      <Introduction :data="intro" logoSVG="/assets/games/memoryMixer/memoryMixerLogo.svg" />
    </div>
    <div
      v-else-if="viewState == ViewState.MiniGame || viewState == ViewState.RoundResults"
      class="h-full min-h-0 grid grid-cols-5"
    >
      <div class="col-span-2 h-full min-h-0 flex flex-col gap-4 p-4">
        <div class="shrink-0 mx-auto">
          <TimeComponent :time-left="grid.timeLeft" />
        </div>
        <div class="shrink-0 flex justify-center items-baseline gap-12 text-4xl text-white">
          <p class="whitespace-nowrap">Round {{ grid.round }}</p>
          <p class="whitespace-nowrap">
            <span class="text-primary text-5xl">{{ grid.active_players }}</span>
            Players left
          </p>
        </div>
        <!-- The round result: every player still in it, who chose right (green) or not (red) -->
        <template v-if="viewState == ViewState.RoundResults">
          <p class="shrink-0 text-4xl text-center text-white">Who found it:</p>
          <AutoScrollList
            class="flex-1 w-4/5 mx-auto text-2xl"
            :items="resultRows"
            :item-key="(row) => row.name"
            list-class="flex flex-col gap-2 p-2"
          >
            <template #item="{ item: row }">
              <n-card
                size="small"
                :class="[
                  'outline',
                  '-outline-offset-[0.5rem]',
                  'outline-[0.5rem]',
                  row.correct ? 'outline-green-500' : 'outline-red-500'
                ]"
                content-class="flex items-center justify-center gap-2 min-w-0 !text-2xl"
              >
                <span class="shrink-0" :class="row.correct ? 'text-green-600' : 'text-red-600'">{{
                  row.correct ? '✓' : '✗'
                }}</span>
                <PlayerName :name="row.name" class="font-bold" />
              </n-card>
            </template>
          </AutoScrollList>
        </template>
        <div v-else-if="grid.phase == 0" class="shrink-0 mt-4 text-center">
          <p class="text-4xl text-white">Memorise the icons!</p>
          <p class="text-2xl text-primary">When the time is up,<br />select the shown icon.</p>
        </div>
        <!-- The guess: who has locked an answer, and how many are still choosing -->
        <template v-else>
          <p class="shrink-0 text-4xl text-center text-white">Answers locked:</p>
          <AutoScrollList
            class="flex-1 w-4/5 mx-auto text-2xl"
            :items="grid.submittedNames"
            :item-key="(name) => name"
            list-class="flex flex-col gap-2 p-2"
          >
            <template #item="{ item: name }">
              <n-card size="small" content-class="min-w-0 !text-2xl">
                <PlayerName :name="name" class="font-bold text-center" />
              </n-card>
            </template>
          </AutoScrollList>
          <MoreCount :count="stillChoosing" class="shrink-0 text-3xl text-center text-white">
            +{{ stillChoosing }} {{ grid.phase == 1 ? 'still choosing' : 'without an answer' }}
          </MoreCount>
        </template>
      </div>
      <div class="col-span-3 h-full min-h-0 p-4">
        <GridView
          :grid="grid"
          :player-submitted="{ playerSubmitted: false, x: -1, y: -1 }"
          :eliminated-players="eliminatedPlayers"
          :isHost="true"
        >
        </GridView>
      </div>
    </div>
    <div v-else-if="viewState == ViewState.Results" class="h-full min-h-0 flex flex-col gap-4 py-4">
      <p class="shrink-0 text-4xl w-full text-center text-white">Final Ranking:</p>
      <AutoScrollList
        class="flex-1 w-4/5 mx-auto text-2xl"
        :items="miniGameResult.results"
        :item-key="(player) => player.name"
        list-class="flex flex-col gap-2 py-2"
      >
        <template #item="{ item: player }">
          <n-card size="small">
            <div class="w-full flex items-center gap-4 text-2xl px-1 min-w-0">
              <span class="w-16 shrink-0 whitespace-nowrap">{{ player.placement }}.</span>
              <PlayerName :name="player.name" class="flex-1 font-bold" />
              <span class="shrink-0 whitespace-nowrap">
                Rounds: <span class="font-bold">{{ player.rounds_won }}</span>
              </span>
            </div>
          </n-card>
        </template>
      </AutoScrollList>
    </div>
  </div>
</template>
