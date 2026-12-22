<script lang="ts" setup>
import { NCard } from 'naive-ui'
import AutoScrollList from '@/components/shared/AutoScrollList.vue'
import PlayerName from '@/components/shared/PlayerName.vue'
import { computed, ref, shallowRef } from 'vue'
import TimeComponent from '../TimeComponent.vue'
import {
  GameStateType,
  MiniGameIntroductionPayload,
  type MiniGamePayloadType
} from '@/flatbuffers/messageClass'
import { type IntroductionData } from '@/components/introduction/Introduction.vue'
import Introduction from '@/components/introduction/Introduction.vue'
import {
  parseCrazyCountingHostPayload,
  parseCrazyCountingResultPayload
} from './CrazyCountingProcessor'
import type { CrazyCountingEntity, CrazyCountingResult } from './CrazyCountingModels'
import CrazyCountingGameView from './CrazyCountingGameView.vue'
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
const entities = shallowRef<CrazyCountingEntity[]>([])
const timeLeft = ref<number>(0)
const submittedPlayers = ref<string[]>([])
// The newest lock on top
const lockedNewestFirst = computed(() => submittedPlayers.value.slice().reverse())
// results
const results = ref<CrazyCountingResult>({
  correct_answer: 0,
  results: []
})

const update = (data: MiniGamePayloadType) => {
  switch (data.gamestatetype()) {
    case GameStateType.CrazyCountingHostEntities: {
      viewState.value = ViewState.MiniGame
      const parsed = parseCrazyCountingHostPayload(data)
      entities.value = parsed.entities
      timeLeft.value = parsed.time_left
      submittedPlayers.value = parsed.submitted
      break
    }
    case GameStateType.CrazyCountingResult: {
      viewState.value = ViewState.Results
      results.value = parseCrazyCountingResultPayload(data)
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
  <div v-if="viewState == ViewState.Introduction" class="h-full">
    <Introduction :data="intro" logoSVG="/assets/games/crazyCounting/crazyCountingLogo.svg" />
  </div>
  <div v-else-if="viewState == ViewState.MiniGame" class="flex w-full h-full min-h-0">
    <!-- By design (owner, 2026-12-18): only who has locked an answer is named -->
    <div class="w-full h-full min-h-0 flex flex-col gap-4 py-4">
      <div class="shrink-0 mx-auto">
        <TimeComponent :timeLeft />
      </div>
      <p class="shrink-0 text-4xl w-full text-center text-white">Answers locked:</p>
      <AutoScrollList
        class="flex-1 w-4/5 mx-auto text-2xl"
        :items="lockedNewestFirst"
        :item-key="(name) => name"
        list-class="flex flex-col gap-2 py-2"
      >
        <template #item="{ item: name }">
          <n-card size="small" content-class="min-w-0 !text-2xl">
            <PlayerName :name="name" class="font-bold text-center" />
          </n-card>
        </template>
      </AutoScrollList>
    </div>
    <div class="relative w-full h-full">
      <CrazyCountingGameView :entities="entities" />
    </div>
  </div>
  <div v-else-if="viewState == ViewState.Results" class="h-full min-h-0 flex flex-col gap-4 py-4">
    <p class="shrink-0 text-8xl w-full text-center text-primary">
      {{ results.correct_answer }}
    </p>
    <p class="shrink-0 text-4xl w-full text-center text-white">Players guesses:</p>
    <AutoScrollList
      class="flex-1 w-11/12 mx-auto text-2xl"
      :items="results.results"
      :item-key="(player) => player.name"
      list-class="grid grid-cols-2 gap-2 py-2"
    >
      <template #item="{ item: player }">
        <n-card size="small">
          <div class="w-full flex items-center gap-4 text-2xl px-2 min-w-0">
            <PlayerName :name="player.name" class="flex-1 font-bold" />
            <span class="shrink-0 font-bold">{{ player.guess }}</span>
          </div>
        </n-card>
      </template>
    </AutoScrollList>
  </div>
</template>
