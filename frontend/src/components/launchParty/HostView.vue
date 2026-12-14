<script lang="ts" setup>
import { computed, ref, defineProps } from 'vue'
import { type IntroductionData } from '@/components/introduction/Introduction.vue'
import Introduction from '@/components/introduction/Introduction.vue'
import {
  GameStateType,
  LaunchPartyLightsPayload,
  MiniGameIntroductionPayload,
  type MiniGamePayloadType
} from '@/flatbuffers/messageClass'
import {
  launchPartyTimeKind,
  parseLaunchPartyResults,
  type LaunchPartyLights,
  type LaunchPartyResults
} from './LaunchPartyProcessor'
import LightsComponent from './LightsComponent.vue'
import { NScrollbar, NCard } from 'naive-ui'
import type { MinigameView } from '@/components/MinigameView'
import { readPayload } from '@/util/readPayload'

const props = defineProps<{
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

const lightsData = ref<LaunchPartyLights>({
  lights: -1
})

// the round being played, from the minigame wrapper
const round = ref(0)
const maxRounds = ref(0)

const resultsData = ref<LaunchPartyResults>({
  is_final: false,
  round: 0,
  max_rounds: 0,
  results: []
})

// One column per round, then the total
const finalColumns = computed(() => ({
  gridTemplateColumns: `2fr repeat(${resultsData.value.max_rounds + 1}, minmax(0, 1fr))`
}))

const update = (data: MiniGamePayloadType) => {
  switch (data.gamestatetype()) {
    case GameStateType.LaunchPartyLights: {
      viewState.value = ViewState.MiniGame
      const lights = readPayload(data, LaunchPartyLightsPayload)

      lightsData.value = {
        lights: Number(lights.lights())
      }
      round.value = data.round()
      maxRounds.value = data.maxRounds()
      break
    }
    case GameStateType.LaunchPartyResult: {
      resultsData.value = parseLaunchPartyResults(data)
      viewState.value = resultsData.value.is_final ? ViewState.Results : ViewState.RoundResults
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
  <div class="h-full">
    <div v-if="viewState == ViewState.Introduction">
      <Introduction :data="intro" logoSVG="/assets/games/launchParty/launchPartyLogo.svg" />
    </div>
    <div v-else-if="viewState == ViewState.MiniGame">
      <div class="h-full w-full flex flex-col justiy-items text-center m-auto mt-16">
        <div>
          <p class="text-4xl w-full text-center text-white mt-4">
            Press the button when all the lights hit green!
          </p>
        </div>
        <div v-if="lightsData.lights != -1">
          <div class="mt-4">
            <LightsComponent :value="lightsData.lights" />
          </div>
        </div>
        <div>
          <p v-if="maxRounds > 0" class="text-4xl w-full text-center text-white mt-4">
            Round {{ round }} of {{ maxRounds }}
          </p>
          <p class="text-4xl w-full text-center text-white mt-4">Get ready!</p>
        </div>
      </div>
    </div>
    <div v-else-if="viewState == ViewState.RoundResults">
      <div class="flex flex-col gap-4 w-full h-full">
        <p class="text-4xl w-full text-center text-white mt-4">
          Round {{ resultsData.round }} results:
        </p>
        <n-scrollbar class="-mb-4">
          <div class="grid gap-4">
            <div class="mx-auto mb-2 w-4/5" v-for="(player, i) in resultsData.results" :key="i">
              <n-card>
                <div class="w-full inline-flex justify-between text-2xl px-1">
                  <p class="inline-flex">
                    <span class="w-16">{{ i + 1 }}.</span
                    ><span class="font-bold col-span-5">{{ player.player }}</span>
                  </p>
                  <p>
                    <span v-if="launchPartyTimeKind(player.reaction_time) == 'too_early'"
                      >Too early</span
                    >
                    <span v-else-if="launchPartyTimeKind(player.reaction_time) == 'too_late'"
                      >Too late</span
                    >
                    <span v-else
                      >reaction time: <span class="font-bold">{{ player.reaction_time }}</span
                      >ms</span
                    >
                  </p>
                </div>
              </n-card>
            </div>
          </div>
        </n-scrollbar>
      </div>
    </div>
    <div v-else-if="viewState == ViewState.Results">
      <div class="flex flex-col gap-4 w-full h-full">
        <p class="text-4xl w-full text-center text-white mt-4">Minigame results:</p>
        <div class="mx-auto mb-2 w-4/5">
          <n-card>
            <div class="w-full grid text-2xl px-1" :style="finalColumns">
              <p class="pl-16">Name</p>
              <p v-for="r in resultsData.max_rounds" :key="r">Round {{ r }}</p>
              <p class="font-bold">Total</p>
            </div>
          </n-card>
        </div>
        <n-scrollbar class="-mb-4">
          <div class="grid gap-4">
            <div class="mx-auto mb-2 w-4/5" v-for="(player, i) in resultsData.results" :key="i">
              <n-card>
                <div class="w-full grid text-2xl px-1" :style="finalColumns">
                  <p class="inline-flex">
                    <span class="w-16">{{ i + 1 }}.</span
                    ><span class="font-bold">{{ player.player }}</span>
                  </p>
                  <p v-for="r in resultsData.max_rounds" :key="r">
                    <template v-if="r > player.round_times.length">-</template>
                    <template
                      v-else-if="launchPartyTimeKind(player.round_times[r - 1]) == 'too_early'"
                      >Too early</template
                    >
                    <template
                      v-else-if="launchPartyTimeKind(player.round_times[r - 1]) == 'too_late'"
                      >Too late</template
                    >
                    <template v-else>{{ player.round_times[r - 1] }}ms</template>
                  </p>
                  <p class="font-bold">{{ player.reaction_time }}ms</p>
                </div>
              </n-card>
            </div>
          </div>
        </n-scrollbar>
      </div>
    </div>
  </div>
</template>
