<script lang="ts" setup>
import { ref } from 'vue'
import { type IntroductionData } from '@/components/introduction/Introduction.vue'
import TimeComponent from '../TimeComponent.vue'
import {
  GameStateType,
  LaunchPartyLightsPayload,
  LaunchPartyPlayerInputPayload,
  LaunchPartyPlayerTimePayload,
  MessageType,
  MiniGameIntroductionPayload,
  MiniGamePayloadType,
  Payload
} from '@/flatbuffers/messageClass'
import {
  launchPartyTimeKind,
  parseLaunchPartyResults,
  type LauncPartyResultPair,
  type LaunchPartyLights,
  type LaunchPartyPlayerFeedback
} from './LaunchPartyProcessor'
import * as flatbuffers from 'flatbuffers'
import { buildMessage, buildMiniGamePayload } from '@/util/flatbufferMessageBuilder'
import { useWebSocketStore } from '@/stores/confettiStore'
import LightsComponent from './LightsComponent.vue'
import PartyButton from '@/components/PartyButton.vue'
import type { MinigameView } from '@/components/MinigameView'
import { readPayload } from '@/util/readPayload'

const websocketStore = useWebSocketStore()

const props = defineProps<{
  width: number
  height: number
}>()

enum ViewState {
  None,
  Introduction,
  MiniGame,
  Results
}

const viewState = ref<ViewState>(ViewState.None)

// introduction
const intro = ref<IntroductionData>({
  title: '',
  description: '',
  time_left: 0
})

const lightsData = ref<LaunchPartyLights>({
  lights: -1
})

const playerFeedback = ref<LaunchPartyPlayerFeedback>({
  reaction_time: -10000
})

// this player's row of the last result: this round's time, or the total on the final result
const personalResult = ref<LauncPartyResultPair>({
  player: '',
  reaction_time: -10000,
  round_times: []
})
const resultIsFinal = ref(false)
const resultRound = ref(0)

let hasSendLag: boolean = false

const update = (data: MiniGamePayloadType) => {
  switch (data.gamestatetype()) {
    case GameStateType.LaunchPartyLights: {
      viewState.value = ViewState.MiniGame
      const lights = readPayload(data, LaunchPartyLightsPayload)

      if (lights.lights() == 4 && !hasSendLag) {
        hasSendLag = true
        sendPlayerAction(false)
      }

      lightsData.value = {
        lights: Number(lights.lights())
      }
      break
    }
    case GameStateType.LaunchPartyPlayerTime: {
      const playerFeedbackPayload = readPayload(data, LaunchPartyPlayerTimePayload)

      playerFeedback.value = {
        reaction_time: Number(playerFeedbackPayload.time())
      }
      break
    }
    case GameStateType.LaunchPartyResult: {
      viewState.value = ViewState.Results
      const results = parseLaunchPartyResults(data)
      resultIsFinal.value = results.is_final
      resultRound.value = results.round

      const own = results.results.find((r) => r.player === websocketStore.clientName)
      if (own) personalResult.value = own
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

const sendPlayerAction = (pressed: boolean) => {
  let builder = new flatbuffers.Builder()

  let playerInput = LaunchPartyPlayerInputPayload.createLaunchPartyPlayerInputPayload(
    builder,
    pressed
  )

  const miniGamePayload = buildMiniGamePayload(
    builder,
    'launchParty',
    GameStateType.LaunchPartyPlayerInput,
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
  <template v-if="viewState == ViewState.Introduction">
    <div class="flex flex-col m-2 text-center gap-4 h-full justify-center items-center">
      <div class="w-full flex justify-center px-8">
        <div>
          <TimeComponent :timeLeft="intro.time_left" />
        </div>
      </div>
      <div>
        <div class="w-full h-full mt-16">
          <p class="text-4xl text-white">{{ intro.description }}</p>
        </div>
      </div>
    </div>
  </template>
  <template v-else-if="viewState == ViewState.MiniGame">
    <div class="mt-32">
      <div class="flex flex-col m-2 text-center gap-4 h-full justify-center items-center">
        <div class="m-auto w-full">
          <p class="text-3xl text-center text-white mt-4">
            Press the button when all the lights hit green!
          </p>
        </div>
        <div v-if="lightsData.lights != -1" class="mt-4">
          <LightsComponent :value="lightsData.lights" />
        </div>
        <div class="m-auto mt-3">
          <PartyButton
            @mousedown="sendPlayerAction(true)"
            :disabled="playerFeedback.reaction_time != -10000"
          >
            <p class="text-4xl m-6">Launch!</p>
          </PartyButton>
        </div>
        <div v-if="playerFeedback.reaction_time != -10000" class="mt-4">
          <p class="text-3xl text-center text-white mt-2">
            <span v-if="playerFeedback.reaction_time < 0">Too early!</span>
            <span v-else
              >reaction time: <span class="font-bold">{{ playerFeedback.reaction_time }}</span
              >ms</span
            >
          </p>
        </div>
      </div>
    </div>
  </template>
  <template v-else-if="viewState == ViewState.Results">
    <div class="h-full w-full flex flex-col mr-auto items-center text-center mt-40">
      <!-- The final result: only the sum of both rounds -->
      <template v-if="resultIsFinal">
        <p class="text-3xl text-center text-white">Total</p>
        <p class="text-4xl text-center text-white mt-4">
          <span class="font-bold">{{ personalResult.reaction_time }}</span
          >ms
        </p>
      </template>
      <template v-else>
        <p class="text-3xl text-center text-white">Round {{ resultRound }}</p>
        <p class="text-4xl text-center text-white mt-4">
          <span v-if="launchPartyTimeKind(personalResult.reaction_time) == 'too_early'"
            >Too early</span
          >
          <span v-else-if="launchPartyTimeKind(personalResult.reaction_time) == 'too_late'"
            >Too late</span
          >
          <span v-else
            >reaction time: <span class="font-bold">{{ personalResult.reaction_time }}</span
            >ms</span
          >
        </p>
      </template>
    </div>
  </template>
</template>
