<script lang="ts" setup>
import { nextTick, ref } from 'vue'
import { type IntroductionData } from '@/components/introduction/Introduction.vue'
import {
  GameStateType,
  MemoryMixerGridPayload,
  MemoryMixerPlayerInputPayload,
  MemoryMixerPlayerSubmittedPayload,
  MemoryMixerResultPayload,
  MemoryMixerRoundResultPayload,
  MessageType,
  MiniGameIntroductionPayload,
  MiniGamePayloadType,
  Payload
} from '@/flatbuffers/messageClass'
import TimeComponent from '../TimeComponent.vue'
import GridView from './GridView.vue'
import {
  processGrid,
  processRoundResult,
  type MemoryMixerGrid,
  type PlayerSubmittedData,
  type MiniGameResult,
  type RoundResult,
  processMiniGameResult
} from './GridProcessor'
import * as flatbuffers from 'flatbuffers'
import { useWebSocketStore } from '@/stores/confettiStore'
import { buildMessage, buildMiniGamePayload } from '@/util/flatbufferMessageBuilder'
import { NCard, NScrollbar } from 'naive-ui'
import PlayerName from '@/components/shared/PlayerName.vue'
import type { MinigameView } from '@/components/MinigameView'
import { readPayload } from '@/util/readPayload'

const websocketStore = useWebSocketStore()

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
// game data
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

// if player has submitted
const playerSubmitted = ref<PlayerSubmittedData>({
  playerSubmitted: false,
  x: -1,
  y: -1
})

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
    case GameStateType.MemoryMixerPlayerSubmitted: {
      const playerSumbitted = readPayload(data, MemoryMixerPlayerSubmittedPayload)

      playerSubmitted.value = {
        playerSubmitted: playerSumbitted.submitted(),
        x: playerSumbitted.x(),
        y: playerSumbitted.y()
      }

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
    case GameStateType.MemoryMixerResult: {
      viewState.value = ViewState.Results
      const miniGameResultPayload = readPayload(data, MemoryMixerResultPayload)

      miniGameResult.value = processMiniGameResult(miniGameResultPayload)
      // The own row in view: a big party's list is longer than a phone
      nextTick(() => document.getElementById('ownResult')?.scrollIntoView({ block: 'nearest' }))

      break
    }
  }
}

const sendPlayerAction = (x: number, y: number) => {
  let builder = new flatbuffers.Builder()

  let playerInput = MemoryMixerPlayerInputPayload.createMemoryMixerPlayerInputPayload(builder, x, y)

  const miniGamePayload = buildMiniGamePayload(
    builder,
    'memoryMixer',
    GameStateType.MemoryMixerPlayerInput,
    playerInput
  )

  websocketStore.sendMessage(
    buildMessage(builder, miniGamePayload, MessageType.MiniGame, Payload.MiniGamePayloadType)
  )
}

defineExpose({
  update
} satisfies MinigameView)
</script>
<template>
  <div
    v-if="viewState == ViewState.Introduction"
    class="flex flex-col p-2 text-center gap-4 h-full min-h-0 justify-center items-center"
  >
    <div class="shrink-0">
      <TimeComponent :timeLeft="intro.time_left" />
    </div>
    <p class="text-4xl text-white">{{ intro.description }}</p>
  </div>
  <div
    v-else-if="viewState == ViewState.MiniGame || viewState == ViewState.RoundResults"
    class="h-full min-h-0 flex flex-col items-center gap-4 p-2"
  >
    <n-card v-if="eliminatedPlayers.includes(websocketStore.clientName)" class="my-auto">
      <p class="font-bold text-2xl w-full text-center">
        You have been eliminated :&#40; <br />Better luck next time!
      </p>
    </n-card>
    <template v-else>
      <div class="shrink-0">
        <TimeComponent :time-left="grid.timeLeft" />
      </div>
      <!-- The grid takes the rest of the column and sizes its cards to it -->
      <div class="flex-1 min-h-0 w-full">
        <GridView
          :grid="grid"
          :player-submitted="playerSubmitted"
          :eliminated-players="eliminatedPlayers"
          :isHost="false"
          @click="sendPlayerAction"
        ></GridView>
      </div>
    </template>
  </div>
  <div v-else-if="viewState == ViewState.Results" class="flex flex-col gap-4 w-full h-full min-h-0">
    <p class="shrink-0 text-4xl w-full text-center text-white mt-4">Final Ranking:</p>
    <n-scrollbar class="flex-1 min-h-0">
      <div class="flex flex-col gap-4 py-2">
        <div
          class="mx-auto w-[90%]"
          v-for="player in miniGameResult.results"
          :key="player.name"
          :id="player.name === websocketStore.clientName ? 'ownResult' : undefined"
        >
          <n-card
            :style="
              player.name === websocketStore.clientName
                ? 'background-color: var(--color-primary-dark); color: white'
                : ''
            "
          >
            <div class="w-full flex items-center gap-2 text-2xl min-w-0">
              <span class="shrink-0 whitespace-nowrap">{{ player.placement }}.</span>
              <PlayerName :name="player.name" class="flex-1 font-bold" />
              <span class="shrink-0 whitespace-nowrap">
                Rounds: <span class="font-bold">{{ player.rounds_won }}</span>
              </span>
            </div>
          </n-card>
        </div>
      </div>
    </n-scrollbar>
  </div>
</template>
