<script setup lang="ts">
import {
  CrazyCountingPlayerInputPayload,
  CrazyCountingPlayerUpdatePayload,
  CrazyCountingResultPayload,
  GameStateType,
  Input,
  MessageType,
  MiniGameIntroductionPayload,
  MiniGamePayloadType,
  Payload
} from '@/flatbuffers/messageClass'
import { formatMilliseconds } from '@/util/funcs'
import { useWebSocketStore } from '@/stores/confettiStore'
import { computed, ref } from 'vue'
import { buildMessage, buildMiniGamePayload } from '../../util/flatbufferMessageBuilder'
import * as flatbuffers from 'flatbuffers'
import PartyButton from '../PartyButton.vue'
import type { IntroductionData } from '../introduction/Introduction.vue'
import TimeComponent from '../TimeComponent.vue'
import type { MinigameView } from '@/components/MinigameView'
import { readPayload } from '@/util/readPayload'

defineProps<{
  width: number
  height: number
}>()

const websocketStore = useWebSocketStore()

interface latest {
  int: number
  timeLeft: number
  submitted: boolean
}

const latestData = ref<latest>({
  int: 0,
  timeLeft: 0,
  submitted: true
})

enum ViewState {
  None,
  Introduction,
  MiniGame,
  Results
}

const viewState = ref<ViewState>(ViewState.None)

const intro = ref<IntroductionData>({
  title: '',
  description: '',
  time_left: 0
})

const result = ref<number>(0)

const isDisabled = computed(
  () => latestData.value.submitted || viewState.value == ViewState.Results
)

const update = (data: MiniGamePayloadType) => {
  switch (data.gamestatetype()) {
    case GameStateType.CrazyCountingPlayerUpdate: {
      viewState.value = ViewState.MiniGame
      const newData = readPayload(data, CrazyCountingPlayerUpdatePayload)
      latestData.value = {
        int: newData.newInt(),
        timeLeft: Number(newData.timeLeft()),
        submitted: newData.submitted()
      }
      break
    }
    case GameStateType.MiniGameIntroduction: {
      viewState.value = ViewState.Introduction
      const newData = readPayload(data, MiniGameIntroductionPayload)
      intro.value = {
        title: newData.name() || '',
        description: newData.instruction() || '',
        time_left: Number(newData.timeLeft())
      }
      break
    }
    case GameStateType.CrazyCountingResult: {
      viewState.value = ViewState.Results
      const newData = readPayload(data, CrazyCountingResultPayload)
      result.value = newData.correctAnswer()
      break
    }
  }
}

defineExpose({
  update
} satisfies MinigameView)

const sendPlayerAction = (action: Input) => {
  let builder = new flatbuffers.Builder()

  let playerInput = CrazyCountingPlayerInputPayload.createCrazyCountingPlayerInputPayload(
    builder,
    action
  )

  const miniGamePayload = buildMiniGamePayload(
    builder,
    'crazyCounting',
    GameStateType.CrazyCountingPlayerInput,
    playerInput
  )

  websocketStore.sendMessage(
    buildMessage(builder, miniGamePayload, MessageType.MiniGame, Payload.MiniGamePayloadType)
  )
}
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
  <!-- The count card on top, the controls in the bottom two fifths -->
  <div
    v-else-if="viewState == ViewState.MiniGame || viewState == ViewState.Results"
    class="w-full h-full min-h-0 flex flex-col gap-2"
  >
    <div class="flex-1 min-h-0 w-full bg-black p-4">
      <div
        style="box-shadow: inset 0.3em 0.3em var(--color-primary)"
        class="bg-slate-100 p-4 rounded-2xl w-full h-full flex flex-col items-center justify-between text-center"
      >
        <div class="shrink-0 text-4xl flex items-center">
          <svg
            xmlns="http://www.w3.org/2000/svg"
            fill="none"
            viewBox="0 0 24 24"
            stroke-width="1.5"
            stroke="currentColor"
            class="w-6 h-6 mr-4"
          >
            <path
              stroke-linecap="round"
              stroke-linejoin="round"
              d="M12 6v6h4.5m4.5 0a9 9 0 1 1-18 0 9 9 0 0 1 18 0Z"
            />
          </svg>
          {{ formatMilliseconds(latestData.timeLeft) }}
        </div>
        <!-- The guess; after the round, struck through beside the right answer when it was off -->
        <div class="shrink-0 flex items-center gap-6">
          <span
            class="text-7xl"
            :class="{
              'diagonal-strike':
                viewState == ViewState.Results && Math.abs(result - latestData.int) != 0
            }"
            >{{ latestData.int }}</span
          >
          <span
            v-if="viewState == ViewState.Results && Math.abs(result - latestData.int) != 0"
            class="text-6xl text-primary"
            >{{ result }}</span
          >
        </div>
        <template v-if="viewState == ViewState.Results">
          <p v-if="Math.abs(result - latestData.int) == 0" class="shrink-0 text-2xl">
            Good job, you are spot on!
          </p>
          <p v-else class="shrink-0 text-2xl">
            You were
            <span class="text-primary text-3xl">{{ Math.abs(result - latestData.int) }}</span>
            off
          </p>
        </template>
        <svg
          xmlns="http://www.w3.org/2000/svg"
          viewBox="0 0 24 24"
          fill="currentColor"
          class="shrink-0 w-12 h-12"
        >
          <path
            v-if="latestData.submitted"
            fill-rule="evenodd"
            d="M12 1.5a5.25 5.25 0 0 0-5.25 5.25v3a3 3 0 0 0-3 3v6.75a3 3 0 0 0 3 3h10.5a3 3 0 0 0 3-3v-6.75a3 3 0 0 0-3-3v-3c0-2.9-2.35-5.25-5.25-5.25Zm3.75 8.25v-3a3.75 3.75 0 1 0-7.5 0v3h7.5Z"
            clip-rule="evenodd"
          />

          <path
            v-else
            d="M18 1.5c2.9 0 5.25 2.35 5.25 5.25v3.75a.75.75 0 0 1-1.5 0V6.75a3.75 3.75 0 1 0-7.5 0v3a3 3 0 0 1 3 3v6.75a3 3 0 0 1-3 3H3.75a3 3 0 0 1-3-3v-6.75a3 3 0 0 1 3-3h9v-3c0-2.9 2.35-5.25 5.25-5.25Z"
          />
        </svg>
      </div>
    </div>
    <!-- Lock on the left, + and - on the right, each a square of half the area's height -->
    <div
      class="shrink-0 h-2/5 min-h-0 bg-secondary rounded-lg p-4 flex gap-4 [container-type:size]"
    >
      <div class="flex-1 min-w-0">
        <PartyButton
          :disabled="isDisabled"
          @click="sendPlayerAction(Input.Submit)"
          btnClass="bg-sky-400"
          >Lock</PartyButton
        >
      </div>
      <div class="shrink-0 flex flex-col gap-4">
        <div class="size-[calc((100cqh_-_1rem)/2)]">
          <PartyButton
            :disabled="isDisabled"
            @click="sendPlayerAction(Input.Increase)"
            btnClass="rounded-full"
            >+</PartyButton
          >
        </div>
        <div class="size-[calc((100cqh_-_1rem)/2)]">
          <PartyButton
            :disabled="isDisabled"
            @click="sendPlayerAction(Input.Decrease)"
            btnClass="rounded-full"
            >-</PartyButton
          >
        </div>
      </div>
    </div>
  </div>
</template>

<style scoped>
.diagonal-strike {
  position: relative;
  display: inline-block;
}

.diagonal-strike::after {
  content: '';
  position: absolute;
  top: 50%;
  left: 50%;
  width: 125%;
  min-width: 90px;
  height: 5px;
  background-color: red;
  transform: translate(-50%, -50%) rotate(-45deg);
  transform-origin: center center;
}
</style>
