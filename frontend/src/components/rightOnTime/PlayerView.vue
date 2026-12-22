<script lang="ts" setup>
import { computed, nextTick, ref } from 'vue'
import TimeComponent from '../TimeComponent.vue'
import { type IntroductionData } from '@/components/introduction/Introduction.vue'
import {
  GameStateType,
  MessageType,
  MiniGameIntroductionPayload,
  MiniGamePayloadType,
  Payload,
  RightOnTimePayload
} from '@/flatbuffers/messageClass'
import { type RightOnTimeData, type RightOnTimeResults } from './RightOnTimeModels'
import * as flatbuffers from 'flatbuffers'
import { buildMessage, buildMiniGamePayload } from '@/util/flatbufferMessageBuilder'
import { useWebSocketStore } from '@/stores/confettiStore'
import { parseRightOnTimePayload, parseRightOnTimeResults } from './RightOnTimeProcessor'
import { NScrollbar, NCard } from 'naive-ui'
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

// Local lock so a tap can never be reverted by a broadcast that was computed
// before the server processed it (see confettiStore's 100ms broadcast cadence).
const hasSubmittedLocally = ref(false)
const submittedRound = ref(0)

const submitted = computed(() => {
  return (
    payloadData.value.submitted.includes(websocketStore.clientName) ||
    (hasSubmittedLocally.value && submittedRound.value === payloadData.value.round)
  )
})

const roundResultTime = ref<number>(0)

// final results
const resultsData = ref<RightOnTimeResults>({
  results: []
})

const update = (data: MiniGamePayloadType) => {
  switch (data.gamestatetype()) {
    case GameStateType.RightOnTime: {
      viewState.value = ViewState.MiniGame

      const incoming = parseRightOnTimePayload(data)
      if (incoming.round !== payloadData.value.round) {
        hasSubmittedLocally.value = false
        // A new round: this round's time is unknown until the player presses (or misses it)
        roundResultTime.value = 0
      }
      payloadData.value = incoming

      // if not pressed in time, lock the button and say not pressed in time
      if (payloadData.value.time >= payloadData.value.target + 9800) {
        if (roundResultTime.value === 0) {
          hasSubmittedLocally.value = true
          submittedRound.value = payloadData.value.round
          roundResultTime.value = 0
        }
      }
      break
    }
    case GameStateType.RightOnTimeResult: {
      viewState.value = ViewState.Results

      resultsData.value = parseRightOnTimeResults(data)
      // The own row in view: a big party's list is longer than a phone
      nextTick(() => document.getElementById('ownResult')?.scrollIntoView({ block: 'nearest' }))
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

const sendPlayerAction = () => {
  if (submitted.value) return

  let builder = new flatbuffers.Builder()

  let playerInput = RightOnTimePayload.createRightOnTimePayload(
    builder,
    payloadData.value.round,
    payloadData.value.target,
    BigInt(payloadData.value.time),
    payloadData.value.fade_out,
    0
  )

  const miniGamePayload = buildMiniGamePayload(
    builder,
    'rightOnTime',
    GameStateType.RightOnTime,
    playerInput
  )

  const sent = websocketStore.sendMessage(
    buildMessage(builder, miniGamePayload, MessageType.MiniGame, Payload.MiniGamePayloadType)
  )

  if (sent) {
    hasSubmittedLocally.value = true
    submittedRound.value = payloadData.value.round
    roundResultTime.value = payloadData.value.time
  }
}

function onTap() {
  if (submitted.value) return
  sendPlayerAction()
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
    v-else-if="viewState == ViewState.MiniGame"
    class="h-full min-h-0 flex flex-col items-center gap-4 p-2"
  >
    <p class="shrink-0 text-3xl whitespace-nowrap">
      Round <span class="text-primary text-5xl">{{ payloadData.round }}</span>
    </p>
    <!-- The button: as big as its area allows, and round on every screen -->
    <div class="flex-1 min-h-0 w-full flex items-center justify-center [container-type:size]">
      <div class="eject-button-hit-area" @click="onTap">
        <button :disabled="submitted" class="eject-button" tabindex="-1">
          <span v-if="submitted">Locked</span>
          <span v-else>Submit</span>
        </button>
      </div>
    </div>
    <div class="shrink-0 w-full grid grid-cols-2 items-start text-center">
      <div :class="{ 'col-span-2': !submitted }">
        <p class="text-4xl">Target:</p>
        <p class="text-primary text-7xl">{{ payloadData.target / 1000 }}s</p>
      </div>
      <div v-if="submitted">
        <p class="text-4xl">Got:</p>
        <p v-if="roundResultTime == 0" class="text-primary text-3xl">
          Not pressed<br />(+{{ payloadData.target / 1000 }}s diff)
        </p>
        <p v-else class="text-primary text-7xl">{{ roundResultTime / 1000 }}s</p>
      </div>
    </div>
  </div>
  <div v-else-if="viewState == ViewState.Results" class="flex flex-col gap-4 w-full h-full min-h-0">
    <p class="shrink-0 text-4xl w-full text-center text-white mt-4">Minigame results:</p>
    <n-card class="shrink-0 w-[90%] mx-auto">
      <div class="w-full flex justify-between text-2xl">
        <span>Name</span>
        <span>Total</span>
      </div>
    </n-card>
    <n-scrollbar class="flex-1 min-h-0">
      <div class="flex flex-col gap-4 py-2">
        <div
          class="mx-auto w-[90%]"
          v-for="player in resultsData.results"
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
              <span class="shrink-0 whitespace-nowrap">{{ player.rank }}.</span>
              <PlayerName :name="player.name" class="flex-1 font-bold" />
              <span class="shrink-0 whitespace-nowrap font-bold"
                >{{ (player.total_diff / 1000).toFixed(1) }}s</span
              >
            </div>
          </n-card>
        </div>
      </div>
    </n-scrollbar>
  </div>
</template>

<style scoped>
.eject-button-hit-area {
  display: inline-flex;
}

/* The press: the button sinks onto its shadow. Sized from its area (a size container), so it stays
   round and on screen from a 320 px phone to an iPad */
.eject-button {
  background-color: red;
  color: white;
  border-radius: 50%;
  width: min(90cqw, 90cqh);
  aspect-ratio: 1/1;
  line-height: 1;
  display: flex;
  justify-content: center;
  align-items: center;
  font-size: 14cqmin;
  box-shadow: 0rem 0.4em 0em 0.04em darkred;
  transition:
    box-shadow 0.3s,
    transform 0.3s;
  /* The hit-area wrapper owns the tap; this element only renders visuals, so
     it can never be the touch target that moves out from under the finger. */
  pointer-events: none;
}

.eject-button:disabled {
  background-color: slategray;
  box-shadow: 0rem 0.1em 0 0.04em black;
}

.eject-button-hit-area:active .eject-button:not(:disabled) {
  transform: translateY(0.3em);
  box-shadow: 0rem 0.1em 0 0.04em darkred;
}
</style>
