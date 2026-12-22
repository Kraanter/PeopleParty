<!-- eslint-disable vue/multi-word-component-names -->
<script setup lang="ts">
import { NScrollbar, NCard } from 'naive-ui'
import { toRefs, computed, nextTick, onMounted, watch } from 'vue'
import { useWebSocketStore, type Leaderboard } from '@/stores/confettiStore'
import PeoplePartyHeader from '@/components/PeoplePartyHeader.vue'
import TimeComponent from '../TimeComponent.vue'
import PartyButton from '../PartyButton.vue'
import AutoScrollList from '@/components/shared/AutoScrollList.vue'
import PlayerName from '@/components/shared/PlayerName.vue'

import * as flatbuffers from 'flatbuffers'
import {
  LeaderboardHostSkipPayload,
  LeaderboardPayload,
  LeaderboardPayloadType,
  LeaderboardPlayerSkipPayload,
  LeaderboardType,
  MessageType,
  Payload
} from '@/flatbuffers/messageClass'
import { buildMessage } from '@/util/flatbufferMessageBuilder'

const props = defineProps<{
  data: Leaderboard
}>()

const websocketStore = useWebSocketStore()

const { data: leaderboard } = toRefs(props)

const sortedLeaderboard = computed(() => {
  const players = leaderboard?.value?.players ?? []
  return [...players].sort((a, b) => a.position - b.position)
})

const timeLeft = computed(() => {
  const time = leaderboard?.value?.time_left ?? 0
  return time
})

// The podium (first three) and the rows under it
const showPodium = computed(() => !!leaderboard.value?.podium && sortedLeaderboard.value.length > 2)
const listed = computed(() =>
  showPodium.value ? sortedLeaderboard.value.slice(3) : sortedLeaderboard.value
)
const listOffset = computed(() => (showPodium.value ? 3 : 0))
// Podium steps left to right: 2nd, 1st, 3rd, with their colours and heights in the podium box
const podiumSteps = computed(() =>
  [
    { index: 1, color: '#c0c0c0', height: 'h-3/4' },
    { index: 0, color: '#ffd700', height: 'h-full' },
    { index: 2, color: '#cd7f32', height: 'h-1/2' }
  ].map((step) => ({ ...step, player: sortedLeaderboard.value[step.index] }))
)

// A phone keeps its own row in view, on every update (the order changes)
const scrollTo = () => {
  const playerCard = document.getElementById('playerCard')
  playerCard?.scrollIntoView({ block: 'nearest' })
}

onMounted(() => {
  scrollTo()
})
watch(
  () => props.data,
  () => nextTick(scrollTo)
)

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

const playerVoteSkipped = computed(() => {
  return leaderboard.value?.vote_skipped?.includes(websocketStore.clientName) ?? false
})

const amountOfPlayersVoteSkipped = computed(() => {
  return leaderboard.value?.vote_skipped?.length ?? 0
})

const minPlayersToSkip = computed(() => {
  const min = Math.ceil((leaderboard?.value?.players.length ?? 1) / 2)
  return min == 0 ? 1 : min
})

const skipLeaderboard = () => {
  let builder = new flatbuffers.Builder()

  let leaderboardMessage = LeaderboardHostSkipPayload.createLeaderboardHostSkipPayload(
    builder,
    true
  )

  let message = LeaderboardPayloadType.createLeaderboardPayloadType(
    builder,
    LeaderboardType.LeaderboardHostSkip,
    LeaderboardPayload.LeaderboardHostSkipPayload,
    leaderboardMessage
  )

  websocketStore.sendMessage(
    buildMessage(builder, message, MessageType.Leaderboard, Payload.LeaderboardPayloadType)
  )
}

const skipVotePlayerLeaderboard = () => {
  if (playerVoteSkipped.value) {
    return
  }

  let builder = new flatbuffers.Builder()

  let skipPayload = LeaderboardPlayerSkipPayload.createLeaderboardPlayerSkipPayload(
    builder,
    builder.createString(websocketStore.clientName)
  )

  let message = LeaderboardPayloadType.createLeaderboardPayloadType(
    builder,
    LeaderboardType.LeaderboardPlayerSkip,
    LeaderboardPayload.LeaderboardPlayerSkipPayload,
    skipPayload
  )

  websocketStore.sendMessage(
    buildMessage(builder, message, MessageType.Leaderboard, Payload.LeaderboardPayloadType)
  )
  console.log('voted to skip leaderboard', websocketStore.clientName)
}
</script>
<template>
  <div v-if="websocketStore.isHosting" class="flex flex-col gap-4 w-full h-full min-h-0">
    <PeoplePartyHeader />
    <div
      v-if="websocketStore.isPaused"
      class="fixed left-0 top-0 h-full w-full justify-center items-center z-30"
    >
      <div
        style="background-color: rgb(0 0 0 / 0.4)"
        class="fixed flex h-full w-full justify-center items-center z-30"
      >
        <div style="background-color: rgb(0 0 0 / 0.65)" class="rounded-xl mb-32">
          <span class="text-6xl text-white m-3 flex">Game is paused</span>
        </div>
      </div>
      <div class="fixed h-full w-full backdrop-blur-xl opacity-60"></div>
    </div>
    <div class="w-full grid grid-cols-3 grid-rows-1 px-24 shrink-0 items-center">
      <div>
        <span v-if="leaderboard.podium" class="text-6xl text-black ml-12">Podium</span>
      </div>
      <div class="mx-auto">
        <TimeComponent :timeLeft="timeLeft" />
      </div>
      <div class="grid grid-cols-2 items-center">
        <div>
          <div v-if="amountOfPlayersVoteSkipped !== 0">
            <span class="text-2xl text-primary">players voted to skip: </span>
            <span class="text-2xl font-bold"
              >{{ amountOfPlayersVoteSkipped }} / {{ minPlayersToSkip }}</span
            >
          </div>
        </div>
        <div class="mx-auto">
          <PartyButton btnClass="w-24" @click="skipLeaderboard">
            <svg
              xmlns="http://www.w3.org/2000/svg"
              viewBox="0 0 24 24"
              fill="currentColor"
              class="size-12 text-white mx-8"
            >
              <path
                d="M5.055 7.06C3.805 6.347 2.25 7.25 2.25 8.69v8.122c0 1.44 1.555 2.343 2.805 1.628L12 14.471v2.34c0 1.44 1.555 2.343 2.805 1.628l7.108-4.061c1.26-.72 1.26-2.536 0-3.256l-7.108-4.061C13.555 6.346 12 7.249 12 8.689v2.34L5.055 7.061Z"
              />
            </svg>
          </PartyButton>
        </div>
      </div>
    </div>
    <!-- The podium: the first three, on steps sized by the podium's own box -->
    <div v-if="showPodium" class="basis-2/5 shrink-0 min-h-0 w-4/5 mx-auto grid grid-cols-3 gap-16">
      <div v-for="step in podiumSteps" :key="step.index" class="h-full min-h-0 flex items-end">
        <n-card
          class="w-full"
          :class="step.height"
          :style="{ backgroundColor: step.color }"
          content-class="flex flex-col justify-between items-center min-w-0 !text-2xl"
        >
          <PlayerName :name="step.player.name" class="font-bold text-4xl max-w-full" />
          <div class="whitespace-nowrap">
            <span class="font-bold">{{ formatOrdinals(step.index + 1) }}.</span> with
            <span class="font-bold">{{ step.player.score }}</span> Points
          </div>
        </n-card>
      </div>
    </div>
    <!-- The rows: bounded by the screen, auto-scrolling when they don't fit (docs/ui-requirements.md §3) -->
    <AutoScrollList
      class="flex-1 w-4/5 mx-auto text-2xl"
      :items="listed"
      :item-key="(player) => player.name"
      list-class="flex flex-col gap-2 py-2 pr-2"
    >
      <template #item="{ item: player, index }">
        <n-card size="small">
          <div class="w-full flex items-center gap-4 text-2xl px-4 min-w-0">
            <!-- don't show ordinals if placement is the same -->
            <span class="w-16 shrink-0 whitespace-nowrap"
              ><span v-if="index + listOffset + 1 === player.position"
                >{{ formatOrdinals(index + listOffset + 1) }}.</span
              ></span
            >
            <span
              v-if="!leaderboard.podium"
              class="w-12 shrink-0"
              :class="player.deltaPosition > 0 ? 'text-green-600' : 'text-red-600'"
            >
              <span class="font-bold flex flex-row" v-if="player.deltaPosition > 0">
                <svg
                  xmlns="http://www.w3.org/2000/svg"
                  fill="none"
                  viewBox="0 0 24 24"
                  stroke-width="1.5"
                  stroke="currentColor"
                  class="size-5 w-7 mt-1"
                >
                  <path
                    stroke-linecap="round"
                    stroke-linejoin="round"
                    d="m4.5 15.75 7.5-7.5 7.5 7.5"
                  />
                </svg>
                <span> {{ Math.abs(player.deltaPosition) }}</span>
              </span>
              <span class="font-bold flex flex-row" v-else-if="player.deltaPosition < 0">
                <svg
                  xmlns="http://www.w3.org/2000/svg"
                  fill="none"
                  viewBox="0 0 24 24"
                  stroke-width="1.5"
                  stroke="currentColor"
                  class="size-5 w-7 mt-1"
                >
                  <path
                    stroke-linecap="round"
                    stroke-linejoin="round"
                    d="m19.5 8.25-7.5 7.5-7.5-7.5"
                  />
                </svg>
                <span> {{ Math.abs(player.deltaPosition) }}</span>
              </span>
            </span>
            <PlayerName :name="player.name" class="flex-1 font-bold" />
            <span class="shrink-0 whitespace-nowrap">
              <span class="font-bold">{{ player.score }}</span> Points
              <span
                v-if="!leaderboard.podium"
                class="text-base"
                :class="player.deltaScore > 0 ? 'text-green-600' : 'text-gray-600'"
              >
                {{ player.deltaScore > 0 ? '+' : '-' }}
                {{ player.deltaScore }}
              </span>
            </span>
          </div>
        </n-card>
      </template>
    </AutoScrollList>
  </div>
  <div v-else class="flex flex-col gap-4 h-full min-h-0">
    <!-- pause screen -->
    <div
      v-if="websocketStore.isPaused"
      class="fixed h-full w-full top-0 left-0 justify-center items-center z-30"
    >
      <div
        style="background-color: rgb(0 0 0 / 0.4)"
        class="fixed flex h-full w-full justify-center items-center z-30"
      >
        <div style="background-color: rgb(0 0 0 / 0.65)" class="rounded-xl m-4">
          <span class="text-6xl text-white m-3 flex">Game is paused</span>
        </div>
      </div>
      <div class="fixed h-full w-full backdrop-blur-xl opacity-60"></div>
    </div>
    <div class="w-full flex justify-center mt-2 shrink-0">
      <p v-if="!leaderboard.podium" class="text-5xl">Leaderboard</p>
      <p v-else class="text-5xl">Podium</p>
    </div>
    <!-- mobile leaderboard -->
    <n-scrollbar id="playerLeaderboard" class="flex-1 min-h-0">
      <div class="mx-auto mr-2 mb-4" v-for="(player, i) in sortedLeaderboard" :key="player.name">
        <n-card
          size="small"
          :id="player.name === websocketStore.clientName ? 'playerCard' : undefined"
          :style="
            player.name === websocketStore.clientName
              ? 'background-color: var(--color-primary-dark); color: white'
              : ''
          "
        >
          <!-- One size smaller on a narrow phone, so the name keeps room next to the points -->
          <div class="w-full flex items-center gap-2 text-xl min-[400px]:text-2xl px-1 min-w-0">
            <!-- don't show ordinals if placement is the same -->
            <span class="w-14 min-[400px]:w-16 shrink-0 whitespace-nowrap"
              ><span v-if="i + 1 === player.position">{{ formatOrdinals(i + 1) }}.</span></span
            >
            <PlayerName :name="player.name" class="flex-1 font-bold" />
            <span class="shrink-0 whitespace-nowrap">
              <span class="font-bold">{{ player.score }}</span> Points
            </span>
          </div>
        </n-card>
      </div>
    </n-scrollbar>
    <!-- vote skip button, in the flow under the list -->
    <div v-if="!playerVoteSkipped" class="shrink-0 w-full flex justify-center pb-4">
      <div>
        <PartyButton btnClass="pb-3 px-3" @click="skipVotePlayerLeaderboard">
          <span class="text-xl">Vote Skip</span>
        </PartyButton>
      </div>
    </div>
  </div>
</template>
