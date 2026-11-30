import { defineStore } from 'pinia'
import * as flatbuffers from 'flatbuffers'
import {
  HostPayloadType,
  JoinPayloadType,
  LeaderboardInformationPayload,
  LeaderboardPayloadType,
  LeaderboardType,
  Message,
  MessageType,
  MiniGamePayloadType,
  PartyPrepHostInformationPayload,
  PartyPrepPayloadType,
  PartyPrepSettingsInformationPayload,
  PartyPrepType,
  PausePayloadType
} from './../flatbuffers/messageClass'
import { computed, ref } from 'vue'
import { useRoute } from 'vue-router'
import { ViewState, useViewStore } from './viewStore'
import { readUnion } from '@/util/readPayload'

const baseUrl = `ws${window.location.protocol === 'https:' ? 's' : ''}:${window.location.host}/confetti`

export type Player = {
  name: string
}

export type Leaderboard = {
  time_left: number
  podium: boolean
  players: LeaderboardPlayer[]
  vote_skipped: string[]
}

export type LeaderboardPlayer = {
  name: string
  position: number
  score: number
  deltaScore: number
  deltaPosition: number
}

export type PartyPrepSettings = {
  number_of_rounds: number
  music_volume: number // client side only
  loop: boolean //client side only
  minigames: {
    name: string
    enabled: boolean
    image: string // client side only
  }[]
}

export const useWebSocketStore = defineStore('websocket', () => {
  const websocket = ref<WebSocket | null>(null)
  const listeners = ref<Function[]>([])
  const partyCode = ref<string>('')
  const route = useRoute()
  const isHosting = computed(() => route.name?.toString().toLowerCase() === 'host')
  const clientName = ref<string>('')
  const viewStore = useViewStore()
  const isConnecting = ref(false)
  const isPaused = ref(false)
  const partyPrepSettings = ref<PartyPrepSettings>({
    number_of_rounds: 0,
    music_volume: 0.5,
    loop: true,
    minigames: []
  })

  function host() {
    if (isConnecting.value) return
    isConnecting.value = true
    websocket.value = new WebSocket(baseUrl + '/host')
    websocket.value.binaryType = 'arraybuffer'
    setUpListeners()
  }

  function join(roomId: string, name: string) {
    websocket.value = new WebSocket(baseUrl + `/join/${roomId}/${name}`)
    websocket.value.binaryType = 'arraybuffer'
    clientName.value = name
    setUpListeners()
  }

  function sendMessage(message: Uint8Array): boolean {
    if (websocket.value && websocket.value.readyState === WebSocket.OPEN) {
      websocket.value.send(message)
      return true
    }
    console.error('WebSocket is not open, message not sent.')
    return false
  }

  function setUpListeners() {
    if (websocket.value) {
      websocket.value.onopen = () => {
        isConnecting.value = false
      }

      websocket.value.onmessage = (event) => {
        if (event.data == '') return
        const uintarray = new Uint8Array(event.data)
        handleMessage(uintarray)
      }

      websocket.value.onclose = (event) => {
        isConnecting.value = false
        // set joining to false, maybe need a better error handling for when the connection is closed
        listeners.value.forEach((listener) => listener(false))
        console.log('WebSocket connection closed: ', event)
        if (partyCode.value) location.reload()
      }
    }
  }

  function subscribe(callback: Function) {
    listeners.value.push(callback)
    // Return an unsubscribe function
    return () => {
      const index = listeners.value.indexOf(callback)
      if (index !== -1) {
        listeners.value.splice(index, 1)
      }
    }
  }

  function nameToCamelCase(name: string) {
    return name.replace(/([-_][a-z])/gi, ($1) => {
      return $1.toUpperCase().replace('-', '').replace('_', '')
    })
  }

  function nameToImagePath(name: string) {
    return '/assets/games/' + nameToCamelCase(name) + '/' + nameToCamelCase(name) + 'Logo.svg'
  }

  function checkMiniGameImageAvailability() {
    partyPrepSettings.value?.minigames.forEach((minigame) => {
      const path = nameToImagePath(minigame.name)
      const img = new Image()
      img.onload = () => {
        minigame.image = path
      }
      img.onerror = () => {
        minigame.image = ''
      }
      img.src = nameToImagePath(minigame.name)
    })
  }

  function handleMessage(data: Uint8Array) {
    const buf = new flatbuffers.ByteBuffer(data)
    const receivedMessage = Message.getRootAsMessage(buf)

    switch (receivedMessage.type()) {
      case MessageType.Host: {
        const hostPayload = readUnion((t) => receivedMessage.payload(t), HostPayloadType)
        partyCode.value = hostPayload.roomId().toString()
        clientName.value = 'Host'
        if (isHosting.value) {
          viewStore.setViewState(ViewState.PartyPrep, [])
        }
        break
      }
      case MessageType.Join: {
        viewStore.setViewState(ViewState.PartyPrep)
        const joinPayload = readUnion((t) => receivedMessage.payload(t), JoinPayloadType)
        listeners.value.forEach((listener) => listener(joinPayload.success()))
        break
      }
      case MessageType.Pause: {
        const pausePayload: PausePayloadType | null = receivedMessage.payload(
          new PausePayloadType()
        )
        if (pausePayload) {
          isPaused.value = pausePayload.pause()
        }
        break
      }
      case MessageType.MiniGame: {
        viewStore.setViewState(ViewState.MiniGame)
        const miniGamePayload = readUnion((t) => receivedMessage.payload(t), MiniGamePayloadType)
        viewStore.setViewData(miniGamePayload)
        listeners.value.forEach((listener) => listener(miniGamePayload))
        break
      }
      case MessageType.PartyPrep: {
        const partyPrepPayload = readUnion((t) => receivedMessage.payload(t), PartyPrepPayloadType)

        if (partyPrepPayload.partypreppayloadType()) viewStore.setViewState(ViewState.PartyPrep)

        switch (partyPrepPayload.partypreptype()) {
          case PartyPrepType.PartyPrepHostInformation: {
            const payload = readUnion(
              (t) => partyPrepPayload.partypreppayload(t),
              PartyPrepHostInformationPayload
            )
            const names = []
            for (let i = 0; i < payload.playersLength(); i++) {
              names.push({ name: decodeURI(payload.players(i)?.name() ?? '') })
            }

            viewStore.setViewData(names.filter((p) => p && !!p.name))
            break
          }
          case PartyPrepType.PartyPrepSettingsInformation: {
            const payload = readUnion(
              (t) => partyPrepPayload.partypreppayload(t),
              PartyPrepSettingsInformationPayload
            )

            const minigames: PartyPrepSettings['minigames'] = []
            for (let i = 0; i < payload.minigamesLength(); i++) {
              // get imageurl from minigame name

              minigames.push({
                name: decodeURI(payload.minigames(i)?.name() ?? ''),
                enabled: payload.minigames(i)?.enabled() ?? false,
                image: ''
              })
            }

            partyPrepSettings.value.number_of_rounds = Number(payload.numberOfRounds())
            partyPrepSettings.value.loop = Number(payload.numberOfRounds()) === 0

            // this is needed because otherwise screen wil flicker
            if (partyPrepSettings.value.minigames.length === 0) {
              partyPrepSettings.value.minigames = minigames
            } else {
              partyPrepSettings.value.minigames.forEach((minigame) => {
                const found = minigames.find((m) => m.name === minigame.name)
                if (found) {
                  minigame.enabled = found.enabled
                }
              })
            }

            checkMiniGameImageAvailability()
            break
          }
        }
        break
      }
      case MessageType.Leaderboard: {
        const leaderboardPayload = readUnion(
          (t) => receivedMessage.payload(t),
          LeaderboardPayloadType
        )
        if (leaderboardPayload.leaderboardpayloadType())
          viewStore.setViewState(ViewState.Leaderboard, [])

        switch (leaderboardPayload.leaderboardtype()) {
          case LeaderboardType.LeaderboardInformation: {
            const payload = readUnion(
              (t) => leaderboardPayload.leaderboardpayload(t),
              LeaderboardInformationPayload
            )
            const newEntries: LeaderboardPlayer[] = []
            for (let i = 0; i < payload.leaderboardLength(); i++) {
              newEntries.push({
                name: decodeURI(payload.leaderboard(i)?.name() ?? ''),
                position: Number(payload.leaderboard(i)?.position()) ?? 0,
                score: Number(payload.leaderboard(i)?.score()) ?? 0,
                deltaScore: Number(payload.leaderboard(i)?.deltaScore()) ?? 0,
                deltaPosition: Number(payload.leaderboard(i)?.deltaPosition()) ?? 0
              })
            }

            const voteSkippedPlayers: string[] = []
            for (let i = 0; i < payload.voteSkippedLength(); i++) {
              const submittedString = payload.voteSkipped(i)
              if (submittedString === null) continue
              voteSkippedPlayers.push(decodeURI(submittedString))
            }
            console.log(
              'vote skipped players',
              voteSkippedPlayers,
              clientName.value,
              voteSkippedPlayers.includes(clientName.value)
            )

            viewStore.setViewData({
              time_left: Number(payload.leaderboardTimeLeft()),
              podium: payload.podium(),
              players: newEntries.filter((p) => p && !!p.name),
              vote_skipped: voteSkippedPlayers
            })
            break
          }
        }
        break
      }
      default: {
        console.log('Received Unknown Message Type')
        break
      }
    }
  }

  return {
    host,
    join,
    sendMessage,
    subscribe,
    partyCode,
    clientName,
    isHosting,
    isPaused,
    partyPrepSettings
  }
})
