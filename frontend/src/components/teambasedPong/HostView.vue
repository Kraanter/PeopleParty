<script lang="ts" setup>
import { ref, shallowRef } from 'vue'
import { type IntroductionData } from '@/components/introduction/Introduction.vue'
import Introduction from '@/components/introduction/Introduction.vue'
import {
  GameStateType,
  MiniGameIntroductionPayload,
  type MiniGamePayloadType
} from '@/flatbuffers/messageClass'
import type {
  TeambasedPongHostData,
  TeambasedPongRoundResult,
  TeambasedPongResult,
  TeambasedPongRoundPrepData
} from './TeambasedPongModels'
import {
  parseTeambasedPongHostPayload,
  parseTeambasedPongRoundResult,
  parseTeambasedPongResult,
  parseTeambasedPongRoundPrepPayload
} from './TeambasedPongProcessor'
import { PongRoundWinner } from './TeambasedPongModels'
import TeambasedPongPrepView from './TeambasedPongPrepView.vue'
import TeambasedPongGameView from './TeambasedPongGameView.vue'
import type { MinigameView } from '@/components/MinigameView'
import { readPayload } from '@/util/readPayload'
import AutoScrollList from '@/components/shared/AutoScrollList.vue'
import PlayerName from '@/components/shared/PlayerName.vue'

defineProps<{
  width: number
  height: number
}>()

enum ViewState {
  None,
  Introduction,
  RoundPrep,
  MiniGame,
  RoundResult,
  Results
}

const viewState = ref<ViewState>(ViewState.None)
const gameViewRef = ref<InstanceType<typeof TeambasedPongGameView>>()

// introduction
const intro = ref<IntroductionData>({
  title: '',
  description: '',
  time_left: 0
})

// host payload data
const payloadData = shallowRef<TeambasedPongHostData>({
  current_round: 0,
  time_left: 0,
  map_width: 800,
  map_height: 600,
  ball_x: 0,
  ball_y: 0,
  paddle_a_x: 0,
  paddle_a_y: 0,
  paddle_b_x: 0,
  paddle_b_y: 0,
  paddle_width: 20,
  paddle_height: 120,
  team_a_players: [],
  team_b_players: []
})

// round result data
const roundResult = ref<TeambasedPongRoundResult>({
  round_winner: PongRoundWinner.TIE,
  winning_player_name: '',
  time_left: 0,
  has_next_round: false,
  next_team_a_players: [],
  next_team_b_players: []
})

// round prep data
const roundPrepData = ref<TeambasedPongRoundPrepData>({
  current_round: 0,
  time_left: 0,
  team_a_players: [],
  team_b_players: []
})

// final results
const results = ref<TeambasedPongResult>({
  results: []
})

const update = (data: MiniGamePayloadType) => {
  switch (data.gamestatetype()) {
    case GameStateType.TeambasedPongHost: {
      viewState.value = ViewState.MiniGame
      payloadData.value = parseTeambasedPongHostPayload(data)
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
    case GameStateType.TeambasedPongRoundResult: {
      viewState.value = ViewState.RoundResult
      roundResult.value = parseTeambasedPongRoundResult(data)
      break
    }
    case GameStateType.TeambasedPongRoundPrep: {
      viewState.value = ViewState.RoundPrep
      roundPrepData.value = parseTeambasedPongRoundPrepPayload(data)
      break
    }
    case GameStateType.TeambasedPongResult: {
      viewState.value = ViewState.Results
      results.value = parseTeambasedPongResult(data)
      break
    }
  }
}

const getRoundWinnerText = () => {
  switch (roundResult.value.round_winner) {
    case PongRoundWinner.TEAM_A_WON:
      return 'Team A (Green) Wins!'
    case PongRoundWinner.TEAM_B_WON:
      return 'Team B (Red) Wins!'
    case PongRoundWinner.TIE:
      return 'Tie! Both teams eliminated!'
    case PongRoundWinner.SINGLE_WINNER:
      return `${roundResult.value.winning_player_name} Wins!`
    default:
      return ''
  }
}

const formatTime = (ms: number) => {
  const seconds = Math.ceil(ms / 1000)
  return seconds.toString()
}

defineExpose({
  update,
  ...(import.meta.env.DEV
    ? {
        // Mirrors update()'s real dispatch (same synchronous viewState/data assignment) — for
        // driving the RoundPrep <-> MiniGame transition (the two-component split) and the
        // real prop-passing path from a dev harness without building fake FlatBuffers.
        __devUpdateRoundPrep: (data: TeambasedPongRoundPrepData) => {
          viewState.value = ViewState.RoundPrep
          roundPrepData.value = data
        },
        __devUpdateHost: (data: TeambasedPongHostData) => {
          viewState.value = ViewState.MiniGame
          payloadData.value = data
        },
        __devSmoothedDirection: (team: 'a' | 'b', name: string) =>
          gameViewRef.value?.__devSmoothedDirection?.(team, name)
      }
    : {})
} satisfies MinigameView)
</script>

<template>
  <template v-if="viewState == ViewState.Introduction">
    <Introduction logoSVG="/assets/logo.svg" :data="intro" />
  </template>

  <div v-else-if="viewState == ViewState.RoundPrep" class="relative w-full h-full min-h-0 p-4">
    <!-- Background: static pong field with blur -->
    <div class="absolute inset-0 flex items-center justify-center prep-background">
      <TeambasedPongPrepView />
    </div>

    <!-- Foreground: round info + team rosters, each roster scrolling when it doesn't fit -->
    <div class="relative z-10 h-full min-h-0 flex flex-col items-center gap-4 p-4">
      <div class="shrink-0 text-5xl text-white font-bold">
        Round {{ roundPrepData.current_round }}
      </div>
      <div class="shrink-0 text-3xl text-white mb-4">
        Starting in {{ formatTime(roundPrepData.time_left) }}s
      </div>
      <div class="flex-1 min-h-0 w-full max-w-[56rem] flex items-start gap-8">
        <div
          class="flex-1 min-w-0 max-h-full min-h-0 flex flex-col bg-green-700 bg-opacity-50 rounded-lg p-6"
        >
          <div class="shrink-0 text-3xl text-white font-bold mb-4">Team A (Green)</div>
          <AutoScrollList
            class="text-2xl text-white"
            :items="roundPrepData.team_a_players"
            :item-key="(player) => player.name"
            list-class="flex flex-col gap-1"
          >
            <template #item="{ item: player }">
              <PlayerName :name="player.name" />
            </template>
          </AutoScrollList>
        </div>
        <div
          class="flex-1 min-w-0 max-h-full min-h-0 flex flex-col bg-red-700 bg-opacity-50 rounded-lg p-6"
        >
          <div class="shrink-0 text-3xl text-white font-bold mb-4">Team B (Red)</div>
          <AutoScrollList
            class="text-2xl text-white"
            :items="roundPrepData.team_b_players"
            :item-key="(player) => player.name"
            list-class="flex flex-col gap-1"
          >
            <template #item="{ item: player }">
              <PlayerName :name="player.name" />
            </template>
          </AutoScrollList>
        </div>
      </div>
    </div>
  </div>

  <template v-else-if="viewState == ViewState.MiniGame">
    <div class="flex flex-col w-full h-full p-4">
      <!-- Round and Time Info — above the field rather than overlaid, so it never covers the ball -->
      <div class="flex justify-between shrink-0 mb-2">
        <div class="text-3xl text-white">Round {{ payloadData.current_round }}</div>
        <div class="text-3xl text-white">Time: {{ formatTime(payloadData.time_left) }}s</div>
      </div>

      <!-- Game area — fills all remaining space; the canvas letterboxes itself into it via
           useGameCanvas's worldSize, the same way TeambasedPongPrepView does in RoundPrep.
           No team rosters here: players see their team colour on their phone and on the
           RoundPrep screen. -->
      <div class="relative flex-1 min-h-0">
        <div class="absolute inset-0">
          <TeambasedPongGameView ref="gameViewRef" :host-data="payloadData" />
        </div>
      </div>
    </div>
  </template>

  <div
    v-else-if="viewState == ViewState.RoundResult"
    class="w-full h-full min-h-0 flex flex-col items-center gap-4 p-8"
  >
    <div class="shrink-0 max-w-full text-6xl text-white font-bold mb-4">
      <p
        v-if="roundResult.round_winner === PongRoundWinner.SINGLE_WINNER"
        class="flex gap-4 min-w-0 whitespace-nowrap"
      >
        <PlayerName :name="roundResult.winning_player_name" /><span class="shrink-0">Wins!</span>
      </p>
      <template v-else>{{ getRoundWinnerText() }}</template>
    </div>
    <!-- By design (owner, 2026-12-18): the next round's teams, not who was knocked out -->
    <template v-if="roundResult.has_next_round">
      <div class="shrink-0 text-4xl text-white mb-4">Next Round Teams:</div>
      <div class="flex-1 min-h-0 w-full max-w-[56rem] flex items-start gap-8">
        <div
          class="flex-1 min-w-0 max-h-full min-h-0 flex flex-col bg-green-700 bg-opacity-50 rounded-lg p-6"
        >
          <div class="shrink-0 text-3xl text-white font-bold mb-4">Team A (Green)</div>
          <AutoScrollList
            class="text-2xl text-white"
            :items="roundResult.next_team_a_players"
            :item-key="(player) => player.name"
            list-class="flex flex-col gap-1"
          >
            <template #item="{ item: player }">
              <PlayerName :name="player.name" />
            </template>
          </AutoScrollList>
        </div>
        <div
          class="flex-1 min-w-0 max-h-full min-h-0 flex flex-col bg-red-700 bg-opacity-50 rounded-lg p-6"
        >
          <div class="shrink-0 text-3xl text-white font-bold mb-4">Team B (Red)</div>
          <AutoScrollList
            class="text-2xl text-white"
            :items="roundResult.next_team_b_players"
            :item-key="(player) => player.name"
            list-class="flex flex-col gap-1"
          >
            <template #item="{ item: player }">
              <PlayerName :name="player.name" />
            </template>
          </AutoScrollList>
        </div>
      </div>
    </template>
  </div>

  <div
    v-else-if="viewState == ViewState.Results"
    class="w-full h-full min-h-0 flex flex-col items-center gap-4 p-8"
  >
    <div class="shrink-0 text-5xl text-white font-bold mb-4">Final Results</div>
    <AutoScrollList
      class="flex-1 w-full max-w-[48rem]"
      :items="results.results"
      :item-key="(result) => result.name"
      list-class="flex flex-col gap-2"
    >
      <template #item="{ item: result }">
        <div class="flex items-center gap-4 bg-gray-800 bg-opacity-70 rounded-lg p-3 min-w-0">
          <div class="w-16 shrink-0 text-4xl text-white font-bold text-center">
            {{ result.placement }}
          </div>
          <PlayerName :name="result.name" class="flex-1 text-3xl text-white" />
          <div class="shrink-0 whitespace-nowrap text-2xl text-white">
            {{ result.rounds_won }} rounds won
          </div>
        </div>
      </template>
    </AutoScrollList>
  </div>
</template>

<style scoped>
.prep-background {
  filter: blur(4px);
  opacity: 0.7;
}
</style>
