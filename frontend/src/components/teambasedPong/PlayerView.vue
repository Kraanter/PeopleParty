<script lang="ts" setup>
import { ref, computed } from 'vue'
import TimeComponent from '../TimeComponent.vue'
import { type IntroductionData } from '@/components/introduction/Introduction.vue'
import {
  GameStateType,
  MiniGameIntroductionPayload,
  type MiniGamePayloadType
} from '@/flatbuffers/messageClass'
import { useWebSocketStore } from '@/stores/confettiStore'
import type {
  TeambasedPongPlayerData,
  TeambasedPongRoundResult,
  TeambasedPongResult,
  TeambasedPongRoundPrepData
} from './TeambasedPongModels'
import {
  parseTeambasedPongPlayerPayload,
  parseTeambasedPongRoundResult,
  parseTeambasedPongResult,
  parseTeambasedPongRoundPrepPayload
} from './TeambasedPongProcessor'
import { PongTeam, PongRoundWinner } from './TeambasedPongModels'
import JoystickComponent from '../shared/JoystickComponent.vue'
import { sendPlayerAction } from '@/util/joystickMessageBuilder'
import type { MinigameView } from '@/components/MinigameView'
import { readPayload } from '@/util/readPayload'
import PlayerName from '@/components/shared/PlayerName.vue'

const websocketStore = useWebSocketStore()

const props = defineProps<{
  width: number
  height: number
}>()

// The joystick fits the column: at most 200 px, 60 % of its width and 35 % of its height
const joystickSize = computed(() =>
  Math.max(80, Math.floor(Math.min(200, props.width * 0.6, props.height * 0.35)))
)

enum ViewState {
  None,
  Introduction,
  RoundPrep,
  MiniGame,
  RoundResult,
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
const payloadData = ref<TeambasedPongPlayerData>({
  current_round: 0,
  time_left: 0,
  your_team: PongTeam.SPECTATOR,
  is_still_playing: true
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

const personalResult = computed(() => {
  return results.value.results.find((result) => result.name === websocketStore.clientName)
})

const update = (data: MiniGamePayloadType) => {
  switch (data.gamestatetype()) {
    case GameStateType.TeambasedPongPlayer: {
      viewState.value = ViewState.MiniGame
      payloadData.value = parseTeambasedPongPlayerPayload(data)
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

const move = ({ y }: any) => {
  // Only send Y axis for pong paddle control
  sendPlayerAction('teambasedPong', 0, y)
}

const stop = () => {
  sendPlayerAction('teambasedPong', 0, 0)
}

const getTeamColor = () => {
  switch (payloadData.value.your_team) {
    case PongTeam.TEAM_A:
      return 'bg-green-700'
    case PongTeam.TEAM_B:
      return 'bg-red-700'
    default:
      return 'bg-gray-700'
  }
}

const getTeamName = () => {
  switch (payloadData.value.your_team) {
    case PongTeam.TEAM_A:
      return 'Team A (Green)'
    case PongTeam.TEAM_B:
      return 'Team B (Red)'
    default:
      return 'Spectator'
  }
}

const getRoundPrepTeamColor = () => {
  const playerName = websocketStore.clientName
  const inTeamA = roundPrepData.value.team_a_players.some((p) => p.name === playerName)
  if (inTeamA) return 'bg-green-700'
  const inTeamB = roundPrepData.value.team_b_players.some((p) => p.name === playerName)
  if (inTeamB) return 'bg-red-700'
  return 'bg-gray-700'
}

const getRoundPrepTeamName = () => {
  const playerName = websocketStore.clientName
  const inTeamA = roundPrepData.value.team_a_players.some((p) => p.name === playerName)
  if (inTeamA) return 'Team A (Green)'
  const inTeamB = roundPrepData.value.team_b_players.some((p) => p.name === playerName)
  if (inTeamB) return 'Team B (Red)'
  return 'Eliminated'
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

const getNextTeamName = () => {
  const playerName = websocketStore.clientName
  const inTeamA = roundResult.value.next_team_a_players.some((p) => p.name === playerName)
  const inTeamB = roundResult.value.next_team_b_players.some((p) => p.name === playerName)

  if (inTeamA) return 'Team A (Green)'
  if (inTeamB) return 'Team B (Red)'
  return 'Not in next round'
}

const isInNextRound = () => {
  const playerName = websocketStore.clientName
  return (
    roundResult.value.next_team_a_players.some((p) => p.name === playerName) ||
    roundResult.value.next_team_b_players.some((p) => p.name === playerName)
  )
}

const formatTime = (ms: number) => {
  const seconds = Math.ceil(ms / 1000)
  return seconds.toString()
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

  <div
    v-else-if="viewState == ViewState.RoundPrep"
    class="flex flex-col items-center justify-center gap-6 w-full h-full min-h-0 p-6"
  >
    <div class="text-4xl text-white font-bold">Round {{ roundPrepData.current_round }}</div>
    <div class="text-2xl text-white">Starting in {{ formatTime(roundPrepData.time_left) }}s</div>
    <div :class="[getRoundPrepTeamColor(), 'p-6 rounded-lg']">
      <div class="text-3xl text-white font-bold text-center">{{ getRoundPrepTeamName() }}</div>
    </div>
  </div>

  <!-- The info on top, the joystick in the rest of the column, sized to it -->
  <div
    v-else-if="viewState == ViewState.MiniGame"
    class="flex flex-col h-full min-h-0 w-full items-center gap-2 p-4 text-center"
  >
    <div class="shrink-0 text-3xl text-white">Round {{ payloadData.current_round }}</div>
    <div class="shrink-0 text-2xl text-white">Time: {{ formatTime(payloadData.time_left) }}s</div>
    <div :class="[getTeamColor(), 'shrink-0 p-4 rounded-lg']">
      <div class="text-4xl text-white font-bold">{{ getTeamName() }}</div>
    </div>
    <div v-if="!payloadData.is_still_playing" class="shrink-0 text-3xl text-red-500 font-bold">
      You've been eliminated!
    </div>

    <div class="flex-1 min-h-0 flex items-center justify-center">
      <JoystickComponent
        :disabled="!payloadData.is_still_playing"
        class="no-project-style"
        :size="joystickSize"
        base-color="lightgray"
        stick-color="black"
        :throttle="100"
        @move="move"
        @stop="stop"
      />
    </div>

    <div class="shrink-0 text-white text-lg">
      {{
        payloadData.is_still_playing
          ? 'Move the joystick UP/DOWN to control your paddle!'
          : 'Watch the game on the big screen!'
      }}
    </div>
  </div>

  <div
    v-else-if="viewState == ViewState.RoundResult"
    class="flex flex-col items-center justify-center gap-6 w-full h-full min-h-0 p-8 text-center"
  >
    <p
      v-if="roundResult.round_winner === PongRoundWinner.SINGLE_WINNER"
      class="flex gap-3 max-w-full min-w-0 whitespace-nowrap text-5xl text-white font-bold"
    >
      <PlayerName :name="roundResult.winning_player_name" /><span class="shrink-0">Wins!</span>
    </p>
    <p v-else class="text-5xl text-white font-bold">{{ getRoundWinnerText() }}</p>

    <template v-if="roundResult.has_next_round">
      <div class="text-3xl text-white">Next Round:</div>
      <div
        v-if="isInNextRound()"
        class="text-4xl text-white font-bold p-6 rounded-lg"
        :class="[getNextTeamName() === 'Team A (Green)' ? 'bg-green-700' : 'bg-red-700']"
      >
        You're in {{ getNextTeamName() }}!
      </div>
      <div v-else class="text-3xl text-red-500 font-bold">You've been eliminated!</div>
    </template>
    <div v-else class="text-3xl text-white">Game Over!</div>
  </div>

  <div
    v-else-if="viewState == ViewState.Results && personalResult"
    class="flex flex-col gap-4 w-full h-full min-h-0 justify-center items-center p-4"
  >
    <div class="text-5xl text-white font-bold">You placed:</div>
    <div class="text-7xl text-white font-bold mb-4">
      {{ formatOrdinals(personalResult.placement) }}
    </div>
    <div class="flex flex-col justify-center items-center bg-gray-800 bg-opacity-70 rounded-lg p-6">
      <div class="text-2xl text-white mb-2">Rounds Won:</div>
      <div class="text-6xl text-white font-bold">{{ personalResult.rounds_won }}</div>
    </div>
  </div>
</template>
