<script setup lang="ts">
import { GameStateType } from '@/flatbuffers/game-state-type'
import {
  MessageType,
  Payload,
  BusinessBailoutPlayerInputPayload,
  MiniGameIntroductionPayload,
  MiniGamePayloadType
} from '@/flatbuffers/messageClass'
import { buildMessage, buildMiniGamePayload } from '@/util/flatbufferMessageBuilder'
import TimeComponent from '../TimeComponent.vue'
import { Builder } from 'flatbuffers'
import { parseBusinessBailoutPlayerPayload } from './parser'
import { ref } from 'vue'
import { useWebSocketStore } from '@/stores/confettiStore'
import MoneyCounter from './components/MoneyCounter.vue'
import type { MinigameView } from '@/components/MinigameView'
import { readPayload } from '@/util/readPayload'

enum ViewState {
  None,
  Introduction,
  MiniGame,
  Result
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

const value = ref(0)
const locked = ref(false)
const fromValue = ref(0)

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
    case GameStateType.BusinessBailoutPlayer: {
      viewState.value = ViewState.MiniGame
      const { value: newValue, locked: newLocked } = parseBusinessBailoutPlayerPayload(payload)

      fromValue.value = value.value
      value.value = newValue
      locked.value = newLocked
    }
  }
}

const webscoketStore = useWebSocketStore()

function click() {
  const builder = new Builder()

  let input = BusinessBailoutPlayerInputPayload.createBusinessBailoutPlayerInputPayload(
    builder,
    true
  )

  const miniGamePayload = buildMiniGamePayload(
    builder,
    'businessBailout',
    GameStateType.BusinessBailoutPlayerInput,
    input
  )

  webscoketStore.sendMessage(
    buildMessage(builder, miniGamePayload, MessageType.MiniGame, Payload.MiniGamePayloadType)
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
  <!-- The price on top, the Sell button as big as the rest of the column allows -->
  <div
    v-else-if="viewState === ViewState.MiniGame"
    class="h-full min-h-0 w-full flex flex-col gap-4 p-2"
  >
    <div
      class="shrink-0 h-32 p-4 bg-slate-100 rounded-2xl flex justify-center items-center [container-type:size]"
    >
      <MoneyCounter :value fill />
    </div>
    <div class="flex-1 min-h-0 w-full flex justify-center items-center [container-type:size]">
      <div class="eject-button-hit-area" @click="click">
        <button :disabled="locked" class="eject-button" tabindex="-1">
          <span v-if="locked">Locked</span>
          <span v-else>Sell</span>
        </button>
      </div>
    </div>
  </div>
</template>
<style scoped>
.eject-button-hit-area {
  display: inline-flex;
}

.eject-button {
  background-color: red;
  color: white;
  border-radius: 50%;
  /* Sized from its area (a size container): round and on screen on every phone and in the desktop
     column */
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
