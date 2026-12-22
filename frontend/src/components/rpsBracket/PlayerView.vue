<script setup lang="ts">
import { GameStateType } from '@/flatbuffers/game-state-type'
import {
  MessageType,
  Payload,
  MiniGameIntroductionPayload,
  MiniGamePayloadType,
  FB_RPSChoice,
  RPSBracketPlayerPayload,
  RPSBracketPlayerInputPayload
} from '@/flatbuffers/messageClass'
import { buildMessage, buildMiniGamePayload } from '@/util/flatbufferMessageBuilder'
import TimeComponent from '../TimeComponent.vue'
import { Builder } from 'flatbuffers'
import { ref } from 'vue'
import { useWebSocketStore } from '@/stores/confettiStore'
import { NCard } from 'naive-ui'
import PartyButton from '../PartyButton.vue'
import PlayerName from '@/components/shared/PlayerName.vue'
import type { MinigameView } from '@/components/MinigameView'
import { readPayload } from '@/util/readPayload'

enum ViewState {
  None,
  Introduction,
  MiniGame
}
const viewState = ref<ViewState>(ViewState.None)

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
enum RPSChoice {
  None = 0,
  Rock = 1,
  Paper = 2,
  Scissors = 3
}

const RPSChoiceMap = {
  [RPSChoice.None]: 'Surrender',
  [RPSChoice.Rock]: 'Rock',
  [RPSChoice.Paper]: 'Paper',
  [RPSChoice.Scissors]: 'Scissors'
}

const RPSMap = {
  [RPSChoice.Rock]: 'Rock',
  [RPSChoice.Paper]: 'Paper',
  [RPSChoice.Scissors]: 'Scissors'
}

interface playerDataPayload {
  choice: RPSChoice
  opponentName: string
  opponentChoice: RPSChoice
  winner: string
  time_left: number
}

// game data
const playerData = ref<playerDataPayload>()

const timerId = ref<ReturnType<typeof setTimeout> | null>(null)
const showMatchResultBool = ref(false)
const firstTime = ref(true)

function startTimer() {
  if (timerId.value) {
    clearTimeout(timerId.value)
  }

  showMatchResultBool.value = true

  timerId.value = setTimeout(() => {
    showMatchResultBool.value = false
  }, 6000)
}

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
    case GameStateType.RPSBracketPlayer: {
      viewState.value = ViewState.MiniGame
      const input = readPayload(payload, RPSBracketPlayerPayload)

      if (firstTime.value) {
        firstTime.value = false
      } else {
        startTimer() // to ensure the match result is shown after match
      }

      playerData.value = {
        choice: (input.choice() || 0) as RPSChoice,
        opponentChoice: (input.opponentChoice() || 0) as RPSChoice,
        opponentName: input.opponentName() || '',
        winner: input.winner() || '',
        time_left: Number(input.remainingTime())
      }
    }
  }
}

const webscoketStore = useWebSocketStore()

const FB_RPSChoiceMap = {
  [RPSChoice.Rock]: FB_RPSChoice.ROCK,
  [RPSChoice.Paper]: FB_RPSChoice.PAPER,
  [RPSChoice.Scissors]: FB_RPSChoice.SCISSORS
}

function player_action(action: RPSChoice) {
  if (action === RPSChoice.None) return
  const builder = new Builder()

  let input = RPSBracketPlayerInputPayload.createRPSBracketPlayerInputPayload(
    builder,
    FB_RPSChoiceMap[action]
  )

  const miniGamePayload = buildMiniGamePayload(
    builder,
    'rpsBracket',
    GameStateType.RPSBracketPlayerInput,
    input
  )

  webscoketStore.sendMessage(
    buildMessage(builder, miniGamePayload, MessageType.MiniGame, Payload.MiniGamePayloadType)
  )
}

function isResultScreen() {
  const data = playerData.value
  if (!data) return false
  return (
    (data.opponentChoice && data.winner != '') ||
    (data.choice != RPSChoice.None && data.choice == data.opponentChoice)
  )
}

defineExpose({ update } satisfies MinigameView)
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
    v-else-if="viewState === ViewState.MiniGame && playerData"
    class="h-full min-h-0 flex flex-col p-2 text-center gap-4"
  >
    <p
      v-if="
        !showMatchResultBool &&
        playerData.winner != '' &&
        playerData.winner != playerData.opponentName
      "
      class="my-auto text-white text-2xl"
    >
      Waiting for opponent...
    </p>
    <p
      v-else-if="!showMatchResultBool && playerData.winner != ''"
      class="my-auto text-white text-2xl"
    >
      You are eliminated<br />
      from this tournament.
    </p>
    <template v-else>
      <!-- The opponent: both screens -->
      <div class="shrink-0 w-full min-w-0">
        <p class="text-2xl text-white">Opponent:</p>
        <PlayerName :name="playerData.opponentName" class="text-5xl text-primary" />
      </div>
      <!-- Won or lost: the result screen only -->
      <template v-if="isResultScreen() && showMatchResultBool">
        <p
          v-if="playerData.winner != '' && playerData.winner != playerData.opponentName"
          class="shrink-0 text-6xl text-primary"
        >
          You Won!
        </p>
        <p v-else-if="playerData.winner != ''" class="shrink-0 text-6xl text-primary">You Lost!</p>
      </template>
      <!-- Both choices: the result screen only -->
      <n-card
        v-if="isResultScreen()"
        class="shrink-0 text-2xl text-white w-full"
        :class="{
          'background-green':
            playerData.winner != '' && playerData.winner != playerData.opponentName,
          'background-red': playerData.winner != '' && playerData.winner == playerData.opponentName
        }"
      >
        <div class="grid grid-cols-2 gap-4 min-w-0">
          <div class="min-w-0">
            <p class="text-xl mb-2">You:</p>
            <div v-if="!Number.isNaN(playerData.choice)">
              <img
                class="m-auto size-20 aspect-square"
                :src="`/assets/games/rpsBracket/${RPSChoiceMap[playerData.choice]?.toLowerCase()}.svg`"
              />
              {{ RPSChoiceMap[playerData.choice] }}
            </div>
          </div>
          <div
            v-if="
              (playerData.opponentChoice && playerData.winner != '') ||
              (playerData.choice != RPSChoice.None &&
                playerData.choice == playerData.opponentChoice)
            "
            class="min-w-0"
          >
            <p class="text-xl mb-2 flex justify-center min-w-0">
              <PlayerName :name="playerData.opponentName" /><span class="shrink-0">:</span>
            </p>
            <div v-if="!Number.isNaN(playerData.opponentChoice)">
              <img
                class="m-auto size-20 aspect-square"
                :src="`/assets/games/rpsBracket/${RPSChoiceMap[playerData.opponentChoice]?.toLowerCase()}.svg`"
              />
              {{ RPSChoiceMap[playerData.opponentChoice] }}
            </div>
          </div>
        </div>
      </n-card>
      <!-- The timer and the choices: the match screen only, the choices at the bottom -->
      <div
        v-if="!isResultScreen() && playerData.time_left > 0"
        class="shrink-0 flex justify-center"
      >
        <TimeComponent :timeLeft="playerData.time_left" />
      </div>
      <div v-if="!isResultScreen()" class="mt-auto shrink-0 w-full grid grid-cols-3 gap-4 px-2">
        <div v-for="(choice, i) in RPSMap" :key="choice">
          <PartyButton
            :disabled="playerData.winner != ''"
            btnClass="py-2 !text-lg"
            :cndClass="{
              '!bg-sky-400': i == playerData.choice,
              'bg-primary': i != playerData.choice
            }"
            @click="player_action(i)"
          >
            <img
              class="size-12 m-auto"
              :src="`/assets/games/rpsBracket/${choice.toLowerCase()}.svg`"
            />
            {{ choice }}
          </PartyButton>
        </div>
      </div>
      <!-- What happens next: the result screen -->
      <p
        v-if="playerData.winner != '' && playerData.winner != playerData.opponentName"
        class="mt-auto shrink-0 text-white text-3xl"
      >
        Waiting for next<br />match to start!
      </p>
      <p v-else-if="playerData.winner != ''" class="mt-auto shrink-0 text-white text-3xl">
        You are eliminated<br />from this tournament.
      </p>
    </template>
  </div>
</template>
<style scoped>
.background-green {
  background-color: rgb(0 255 0 / 0.5);
}

.background-red {
  background-color: rgb(255 0 0 / 0.5);
}
</style>
