<script lang="ts" setup>
import { ref, computed } from 'vue'
import TimeComponent from '../TimeComponent.vue'
import { type IntroductionData } from '@/components/introduction/Introduction.vue'
import {
  GameStateType,
  MiniGameIntroductionPayload,
  MiniGamePayloadType
} from '@/flatbuffers/messageClass'
import { useWebSocketStore } from '@/stores/confettiStore'
import type { HighwayHustlePlayerData, HighwayHustleResult } from './HighwayHustleModels'
import {
  parseHighwayHustlePlayerPayload,
  parseHighwayHustleResultPayload
} from './HighwayHustleProcessor'
import JoystickComponent from '@/components/shared/JoystickComponent.vue'
import { getPlayerSprite, getPlayerSpriteDimensions } from './HighwayHustleSpriteMap'
import { sendPlayerAction, sendPlayerEvent } from '@/util/joystickMessageBuilder'
import type { MinigameView } from '@/components/MinigameView'
import { readPayload } from '@/util/readPayload'

const websocketStore = useWebSocketStore()

const props = defineProps<{
  width: number
  height: number
}>()

// The joystick fits the column: at most 200 px, 60 % of its width and 30 % of its height
const joystickSize = computed(() =>
  Math.max(80, Math.floor(Math.min(200, props.width * 0.6, props.height * 0.3)))
)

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

// player payload data
const payloadData = ref<HighwayHustlePlayerData>({
  score: 0,
  isDead: false,
  carType: 0
})

// minigame results
const results = ref<HighwayHustleResult>({
  results: []
})

const personalResult = computed(() => {
  return results.value.results.find((result) => result.name === websocketStore.clientName)
})

const update = (data: MiniGamePayloadType) => {
  switch (data.gamestatetype()) {
    case GameStateType.HighwayHustlePlayer: {
      viewState.value = ViewState.MiniGame

      payloadData.value = parseHighwayHustlePlayerPayload(data)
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
    case GameStateType.HighwayHustleResult: {
      viewState.value = ViewState.Results
      results.value = parseHighwayHustleResultPayload(data)
      break
    }
  }
}

const move = ({ x, y }: any) => {
  sendPlayerAction('highwayHustle', x, y)
}

const pr = new Intl.PluralRules('en-US', { type: 'ordinal' })
const suffixes = new Map([
  ['one', 'st'],
  ['two', 'nd'],
  ['few', 'rd'],
  ['other', 'th']
])
const formatOrdinals = (n: number) => {
  const rule = pr.select(n)
  const suffix = suffixes.get(rule)
  return `${n}${suffix}`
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
  <!-- The car and score on top, the joystick in the rest of the column, sized to it -->
  <div
    v-else-if="viewState == ViewState.MiniGame"
    class="flex flex-col h-full min-h-0 w-full items-center gap-2 p-2"
  >
    <div class="shrink-0 text-3xl">your car:</div>
    <img
      class="max-h-[15%] min-h-0 w-auto object-contain"
      :src="getPlayerSprite(payloadData.carType)"
      :width="getPlayerSpriteDimensions(payloadData.carType).width * 3"
      :height="getPlayerSpriteDimensions(payloadData.carType).height * 3"
    />
    <div class="shrink-0 my-4 flex flex-col items-center">
      <div class="text-2xl">Your score:</div>
      <div class="text-white text-6xl mt-2 bg-gray-600 p-2 rounded-2xl">
        {{ Math.max(0, payloadData.score) }}
      </div>
    </div>
    <div class="flex-1 min-h-0 flex items-center justify-center p-4">
      <JoystickComponent
        :disabled="payloadData.isDead"
        class="no-project-style"
        :size="joystickSize"
        base-color="lightgray"
        stick-color="black"
        :throttle="100"
        @move="move"
        @start="sendPlayerEvent('highwayHustle', 'start')"
        @stop="sendPlayerEvent('highwayHustle', 'stop')"
      />
    </div>
  </div>
  <div
    v-else-if="viewState == ViewState.Results && personalResult"
    class="flex flex-col gap-4 w-full h-full min-h-0 justify-center items-center p-2"
  >
    <img
      class="max-h-[15%] min-h-0 w-auto object-contain"
      :src="getPlayerSprite(payloadData.carType)"
      :width="getPlayerSpriteDimensions(payloadData.carType).width * 3"
      :height="getPlayerSpriteDimensions(payloadData.carType).height * 3"
    />
    <div class="text-3xl">you got:</div>
    <div class="text-6xl">{{ formatOrdinals(personalResult.placement) }}</div>
    <div class="my-4 flex flex-col items-center">
      <div class="text-2xl">Your score:</div>
      <div class="text-white text-6xl mt-4 bg-gray-600 p-2 rounded-2xl">
        {{ Math.round(personalResult.score) }}
      </div>
    </div>
  </div>
</template>
<style scoped></style>
