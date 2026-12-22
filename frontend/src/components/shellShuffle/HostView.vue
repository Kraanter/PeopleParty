<script lang="ts" setup>
import { ref, computed } from 'vue'
import { type IntroductionData } from '@/components/introduction/Introduction.vue'
import Introduction from '@/components/introduction/Introduction.vue'
import {
  GameStateType,
  MiniGameIntroductionPayload,
  type MiniGamePayloadType
} from '@/flatbuffers/messageClass'
import {
  parseShellShuffleHostPayload,
  parseShellShuffleRoundResult,
  parseShellShuffleResult
} from './ShellShuffleProcessor'
import type {
  ShellShuffleRoundResult,
  ShellShuffleResult,
  ShellShuffleResultPair
} from './ShellShuffleModels'
import { ShellShufflePhase } from './ShellShuffleModels'
import ShellShuffleGameView from './ShellShuffleGameView.vue'
import type { MinigameView } from '@/components/MinigameView'
import { readPayload } from '@/util/readPayload'
import AutoScrollList from '@/components/shared/AutoScrollList.vue'
import PlayerName from '@/components/shared/PlayerName.vue'

defineProps<{
  width: number
  height: number
}>()

// ─── State ───────────────────────────────────────────────────────────────────

enum ViewState {
  None,
  Introduction,
  MiniGame,
  Results
}

const viewState = ref<ViewState>(ViewState.None)
const intro = ref<IntroductionData>({ title: '', description: '', time_left: 0 })
const gameViewRef = ref<InstanceType<typeof ShellShuffleGameView>>()

const roundResult = ref<ShellShuffleRoundResult | null>(null)
const gameResult = ref<ShellShuffleResult | null>(null)

// ─── Podium ──────────────────────────────────────────────────────────────────

type PodiumGroup = { placement: number; players: ShellShuffleResultPair[] }

const podium = computed(() => {
  const sorted = gameResult.value?.results.slice().sort((a, b) => a.placement - b.placement) ?? []
  // Group consecutive same-placement entries into distinct groups
  const groups: PodiumGroup[] = []
  for (const r of sorted) {
    const last = groups[groups.length - 1]
    if (last && last.placement === r.placement) {
      last.players.push(r)
    } else {
      groups.push({ placement: r.placement, players: [r] })
    }
  }
  return {
    slots: groups.slice(0, 3), // top 3 distinct placement groups for the podium
    rest: groups.slice(3).flatMap((g) => g.players) // everyone beyond the 3rd distinct group
  }
})

// The three steps, left to right: their colours and sizes (rem, under the host scale)
const STEPS = [
  {
    slot: 1,
    nameColor: 'text-gray-200',
    namesWidth: 'w-72',
    cup: '#9ca3af',
    cupClass: 'w-28 h-32',
    rim: '#6b7280',
    rimClass: 'w-32 h-5',
    base: '#374151',
    baseClass: 'w-40 h-24',
    ordinalClass: 'text-3xl text-gray-300'
  },
  {
    slot: 0,
    nameColor: 'text-yellow-300',
    namesWidth: 'w-80',
    cup: '#d97706',
    cupClass: 'w-32 h-36',
    rim: '#92400e',
    rimClass: 'w-36 h-6',
    base: '#4b3a14',
    baseClass: 'w-44 h-32',
    ordinalClass: 'text-4xl text-yellow-300'
  },
  {
    slot: 2,
    nameColor: 'text-amber-600',
    namesWidth: 'w-72',
    cup: '#b45309',
    cupClass: 'w-28 h-28',
    rim: '#78350f',
    rimClass: 'w-32 h-5',
    base: '#374151',
    baseClass: 'w-40 h-[4.5rem]',
    ordinalClass: 'text-3xl text-amber-700'
  }
]
const podiumSteps = computed(() =>
  STEPS.flatMap((step) => {
    const group = podium.value.slots[step.slot]
    return group ? [{ ...step, group }] : []
  })
)

// ─── Ordinal formatting ───────────────────────────────────────────────────────

const pr = new Intl.PluralRules('en-US', { type: 'ordinal' })
const suffixes = new Map([
  ['one', 'st'],
  ['two', 'nd'],
  ['few', 'rd'],
  ['other', 'th']
])
const formatOrdinals = (n: number) => `${n}${suffixes.get(pr.select(n))}`

// ─── Update handler ───────────────────────────────────────────────────────────

const update = (data: MiniGamePayloadType) => {
  switch (data.gamestatetype()) {
    case GameStateType.ShellShuffleHost: {
      viewState.value = ViewState.MiniGame
      const parsed = parseShellShuffleHostPayload(data)
      // Clear round result overlay when leaving ROUND_RESULT phase
      if (parsed.phase !== ShellShufflePhase.ROUND_RESULT) {
        roundResult.value = null
      }
      gameViewRef.value?.push(parsed)
      break
    }
    case GameStateType.ShellShuffleRoundResult: {
      roundResult.value = parseShellShuffleRoundResult(data)
      break
    }
    case GameStateType.ShellShuffleResult: {
      viewState.value = ViewState.Results
      gameResult.value = parseShellShuffleResult(data)
      break
    }
    case GameStateType.MiniGameIntroduction: {
      viewState.value = ViewState.Introduction
      const p = readPayload(data, MiniGameIntroductionPayload)
      intro.value = {
        title: p.name() || '',
        description: p.instruction() || '',
        time_left: Number(p.timeLeft())
      }
      break
    }
  }
}

defineExpose({ update } satisfies MinigameView)
</script>

<template>
  <template v-if="viewState === ViewState.Introduction">
    <Introduction logoSVG="/assets/games/shellShuffle/shellShuffleLogo.svg" :data="intro" />
  </template>

  <template v-else-if="viewState === ViewState.MiniGame">
    <ShellShuffleGameView ref="gameViewRef" :round-result="roundResult" />
  </template>

  <div
    v-else-if="viewState === ViewState.Results"
    class="flex flex-col w-full h-full min-h-0 bg-black text-white overflow-hidden"
  >
    <div class="shrink-0 text-center text-4xl font-bold text-yellow-300 pt-5 pb-2">
      Shell Shuffle Results
    </div>

    <!-- The podium: 2nd (left), 1st (center), 3rd (right); a shared place stacks its names -->
    <div class="flex-1 min-h-0 flex items-end justify-center gap-10 px-12">
      <div
        v-for="step in podiumSteps"
        :key="step.slot"
        class="min-h-0 max-h-full flex flex-col items-center"
      >
        <AutoScrollList
          class="max-h-[9rem] mb-2 text-3xl font-bold"
          :class="[step.namesWidth, step.nameColor]"
          :items="step.group.players"
          :item-key="(player) => player.name"
          list-class="flex flex-col items-center gap-0.5"
        >
          <template #item="{ item: player }">
            <PlayerName :name="player.name" class="text-center" />
          </template>
        </AutoScrollList>
        <div
          class="shrink-0 rounded-b-lg"
          :class="step.cupClass"
          :style="{
            background: step.cup,
            clipPath: 'polygon(15% 0%, 85% 0%, 100% 100%, 0% 100%)'
          }"
        ></div>
        <div
          class="shrink-0 rounded"
          :class="step.rimClass"
          :style="{ background: step.rim }"
        ></div>
        <div
          class="shrink-0 rounded-t-md flex flex-col items-center justify-end pb-3"
          :class="step.baseClass"
          :style="{ background: step.base }"
        >
          <div class="font-bold" :class="step.ordinalClass">
            {{ formatOrdinals(step.group.placement) }}
          </div>
        </div>
      </div>
    </div>

    <!-- Everyone past the third place -->
    <AutoScrollList
      v-if="podium.rest.length > 0"
      class="shrink-0 max-h-[40%] px-8 pb-4"
      :items="podium.rest"
      :item-key="(player) => player.name"
      list-class="flex flex-col"
    >
      <template #item="{ item: player }">
        <div class="flex items-center gap-3 border-b border-white border-opacity-10 py-2 min-w-0">
          <span
            class="w-16 shrink-0 text-right text-2xl font-bold text-gray-400 whitespace-nowrap"
            >{{ formatOrdinals(player.placement) }}</span
          >
          <PlayerName :name="player.name" class="flex-1 text-2xl text-gray-200" />
          <span class="shrink-0 whitespace-nowrap text-xl text-gray-500"
            >{{ player.rounds_survived }} round{{ player.rounds_survived !== 1 ? 's' : '' }}</span
          >
        </div>
      </template>
    </AutoScrollList>
  </div>
</template>
