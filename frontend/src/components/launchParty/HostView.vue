<script lang="ts" setup>
import { computed, ref } from 'vue'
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
import { NCard } from 'naive-ui'
import AutoScrollList from '@/components/shared/AutoScrollList.vue'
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

// The rank, the name, one column per round, then the total
const finalColumns = computed(() => ({
  gridTemplateColumns: `4rem minmax(0, 2fr) repeat(${resultsData.value.max_rounds + 1}, minmax(0, 1fr))`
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
  <div class="h-full min-h-0">
    <div v-if="viewState == ViewState.Introduction" class="h-full">
      <Introduction :data="intro" logoSVG="/assets/games/launchParty/launchPartyLogo.svg" />
    </div>
    <div
      v-else-if="viewState == ViewState.MiniGame"
      class="h-full min-h-0 flex flex-col items-center justify-center gap-8 text-center"
    >
      <p class="shrink-0 text-4xl text-white">Press the button when all the lights hit green!</p>
      <LightsComponent
        v-if="lightsData.lights != -1"
        class="shrink-0 w-[60rem] max-w-full"
        :value="lightsData.lights"
      />
      <div class="shrink-0 flex flex-col gap-4">
        <p v-if="maxRounds > 0" class="text-4xl text-white">Round {{ round }} of {{ maxRounds }}</p>
        <p class="text-4xl text-white">Get ready!</p>
      </div>
    </div>
    <div
      v-else-if="viewState == ViewState.RoundResults"
      class="h-full min-h-0 flex flex-col gap-4 py-4"
    >
      <p class="shrink-0 text-4xl w-full text-center text-white">
        Round {{ resultsData.round }} results:
      </p>
      <AutoScrollList
        class="flex-1 w-4/5 mx-auto text-2xl"
        :items="resultsData.results"
        :item-key="(player) => player.player"
        list-class="flex flex-col gap-2 py-2"
      >
        <template #item="{ item: player, index }">
          <n-card size="small">
            <div class="w-full flex items-center gap-4 text-2xl px-1 min-w-0">
              <span class="w-16 shrink-0 whitespace-nowrap">{{ index + 1 }}.</span>
              <PlayerName :name="player.player" class="flex-1 font-bold" />
              <span class="shrink-0 whitespace-nowrap">
                <template v-if="launchPartyTimeKind(player.reaction_time) == 'too_early'"
                  >Too early</template
                >
                <template v-else-if="launchPartyTimeKind(player.reaction_time) == 'too_late'"
                  >Too late</template
                >
                <template v-else
                  >reaction time: <span class="font-bold">{{ player.reaction_time }}</span
                  >ms</template
                >
              </span>
            </div>
          </n-card>
        </template>
      </AutoScrollList>
    </div>
    <div v-else-if="viewState == ViewState.Results" class="h-full min-h-0 flex flex-col gap-4 py-4">
      <p class="shrink-0 text-4xl w-full text-center text-white">Minigame results:</p>
      <!-- The header and the rows share one column template, so their columns line up -->
      <n-card size="small" class="shrink-0 w-4/5 mx-auto">
        <div class="grid items-center gap-4 text-2xl px-1" :style="finalColumns">
          <span></span>
          <span>Name</span>
          <span v-for="r in resultsData.max_rounds" :key="r" class="whitespace-nowrap"
            >Round {{ r }}</span
          >
          <span class="font-bold">Total</span>
        </div>
      </n-card>
      <AutoScrollList
        class="flex-1 w-4/5 mx-auto text-2xl"
        :items="resultsData.results"
        :item-key="(player) => player.player"
        list-class="flex flex-col gap-2 py-2"
      >
        <template #item="{ item: player, index }">
          <n-card size="small">
            <div class="grid items-center gap-4 text-2xl px-1" :style="finalColumns">
              <span class="whitespace-nowrap">{{ index + 1 }}.</span>
              <PlayerName :name="player.player" class="font-bold" />
              <span v-for="r in resultsData.max_rounds" :key="r" class="whitespace-nowrap">
                <template v-if="r > player.round_times.length">-</template>
                <template v-else-if="launchPartyTimeKind(player.round_times[r - 1]) == 'too_early'"
                  >Too early</template
                >
                <template v-else-if="launchPartyTimeKind(player.round_times[r - 1]) == 'too_late'"
                  >Too late</template
                >
                <template v-else>{{ player.round_times[r - 1] }}ms</template>
              </span>
              <span class="font-bold whitespace-nowrap">{{ player.reaction_time }}ms</span>
            </div>
          </n-card>
        </template>
      </AutoScrollList>
    </div>
  </div>
</template>
