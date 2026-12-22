<script setup lang="ts">
import { NCard } from 'naive-ui'
import PartyQrCode from './PartyQrCode.vue'
import PeoplePartyLogo from '../PeoplePartyLogo.vue'
import PartyButton from '../PartyButton.vue'
import { computed, ref, toRefs } from 'vue'
import type { Player } from '@/stores/confettiStore'
import PartySettings from './PartySettings.vue'
import AutoScrollList from '@/components/shared/AutoScrollList.vue'
import PlayerName from '@/components/shared/PlayerName.vue'

const props = defineProps<{
  partyCode: string
  data: Player[]
}>()
const { data, partyCode } = toRefs(props)

const playerCount = computed(() => data.value?.length ?? 0)

const showSettings = ref(false)

const hostName = computed(() => window.location.host)

const emit = defineEmits(['click'])
</script>
<template>
  <div class="w-full h-full max-h-full">
    <div class="grid max-h-full grid-cols-3 gap-x-12 gap-y-4 grid-rows-5 pb-4 h-full w-full">
      <div class="col-start-2 col-span-2 w-full h-full">
        <PeoplePartyLogo />
      </div>
      <div class="row-span-5 row-start-1 w-full h-full min-h-0 flex flex-col justify-between gap-4">
        <div class="grid grid-cols-3 grid-rows-2">
          <div class="row-start-2 col-start-3">
            <PartyButton
              @click="showSettings = !showSettings"
              btnClass="flex justify-center items-center"
              ><span class="text-xl">{{ showSettings ? 'Players' : 'Settings' }}</span>
            </PartyButton>
          </div>
        </div>
        <n-card>
          <div class="w-full h-full flex flex-col justify-center items-center">
            <span class="text-lg xl:text-xl mb-2"
              >Join now at <span class="font-bold">{{ hostName }}</span></span
            >
            <span class="text-4xl text-center font-semibold">Party Code:</span>
            <span id="partyCode" class="text-6xl text-center font-extrabold my-4">{{
              partyCode
            }}</span>
            <PartyQrCode />
            <div class="mx-auto mt-4 text-2xl flex gap-4">
              <svg
                xmlns="http://www.w3.org/2000/svg"
                viewBox="0 0 24 24"
                fill="currentColor"
                class="w-8 h-8"
              >
                <path
                  fill-rule="evenodd"
                  d="M8.25 6.75a3.75 3.75 0 1 1 7.5 0 3.75 3.75 0 0 1-7.5 0ZM15.75 9.75a3 3 0 1 1 6 0 3 3 0 0 1-6 0ZM2.25 9.75a3 3 0 1 1 6 0 3 3 0 0 1-6 0ZM6.31 15.117A6.745 6.745 0 0 1 12 12a6.745 6.745 0 0 1 6.709 7.498.75.75 0 0 1-.372.568A12.696 12.696 0 0 1 12 21.75c-2.305 0-4.47-.612-6.337-1.684a.75.75 0 0 1-.372-.568 6.787 6.787 0 0 1 1.019-4.38Z"
                  clip-rule="evenodd"
                />
                <path
                  d="M5.082 14.254a8.287 8.287 0 0 0-1.308 5.135 9.687 9.687 0 0 1-1.764-.44l-.115-.04a.563.563 0 0 1-.373-.487l-.01-.121a3.75 3.75 0 0 1 3.57-4.047ZM20.226 19.389a8.287 8.287 0 0 0-1.308-5.135 3.75 3.75 0 0 1 3.57 4.047l-.01.121a.563.563 0 0 1-.373.486l-.115.04c-.567.2-1.156.349-1.764.441Z"
                />
              </svg>
              {{ playerCount }}
            </div>
          </div>
        </n-card>
        <div>
          <PartyButton
            id="startGame"
            @click="emit('click')"
            btnClass="py-4 md:py-8"
            :disabled="playerCount < 1"
            >{{ playerCount < 1 ? 'Waiting for players...' : 'Start Game' }}
          </PartyButton>
        </div>
      </div>
      <div
        class="col-span-2 row-span-4 h-full min-h-0 flex flex-col backdrop-blur-xl p-4 rounded-3xl"
      >
        <!-- The lobby stays up: a slower cycle than a results screen's -->
        <AutoScrollList
          v-if="data.length > 0 && !showSettings"
          class="flex-1 text-2xl"
          :items="data"
          :item-key="(player) => player.name"
          list-class="grid grid-cols-2 gap-4 pb-2 pr-2"
          :hold-ms="3000"
          :pass-ms="8000"
        >
          <template #item="{ item: player }">
            <n-card class="font-bold text-center">
              <PlayerName :name="player.name" class="text-2xl" />
            </n-card>
          </template>
        </AutoScrollList>
        <div v-else-if="showSettings" class="flex-1 min-h-0 overflow-y-auto">
          <PartySettings :player-count="playerCount"></PartySettings>
        </div>
        <div v-else class="flex items-center justify-center h-full">
          <span class="text-4xl font-semibold"> Join using the party code on the left! </span>
        </div>
      </div>
    </div>
  </div>
</template>
