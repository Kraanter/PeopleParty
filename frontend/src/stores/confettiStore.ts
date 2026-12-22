import { defineStore } from 'pinia'
import * as flatbuffers from 'flatbuffers'
import {
  ConnectionPayloadType,
  ConnectionState,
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
  PausePayloadType,
  ResumePayloadType
} from './../flatbuffers/messageClass'
import { computed, ref } from 'vue'
import { useRoute } from 'vue-router'
import { ViewState, useViewStore } from './viewStore'
import { readUnion } from '@/util/readPayload'
import {
  clearSession,
  loadSession,
  saveSession,
  type SessionRole,
  type StoredSession
} from '@/util/session'

const baseUrl = `ws${window.location.protocol === 'https:' ? 's' : ''}://${window.location.host}/confetti`

// Application close codes, mirrored from backend/src/util/connection.h
const CLOSE_PARTY_ENDED = 4000
const CLOSE_SESSION_EXPIRED = 4001
const CLOSE_SUPERSEDED = 4002
// Sent by the host page itself on unload, so a refresh ends the party (only a lost connection
// is resumed for the host)
const CLOSE_HOST_LEFT = 4003

// Backoff between resume attempts. The backend keeps a dropped player for 15s (host: 30s), so
// retry fast; the server ends the attempt loop itself by answering "session expired".
const RECONNECT_DELAYS_MS = [250, 500, 1000, 2000]
// The backend sends an empty heartbeat frame every 5s: a socket silent for longer is dead
const STALE_SOCKET_MS = 12000
const WATCHDOG_INTERVAL_MS = 2000

/**
 * `open`: connected (or never connected yet: `idle`). `reconnecting`: the socket dropped and a
 * resume is being retried. `expired` / `ended` / `superseded`: terminal, the user must act.
 */
export type ConnectionStatus = 'idle' | 'open' | 'reconnecting' | 'expired' | 'ended' | 'superseded'

/** Host-only: a player's connection changed (shown as a snackbar). */
export interface ConnectionNotice {
  id: number
  name: string
  state: ConnectionState
}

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
    min_players: number // non-host players, from the backend's minigame registry
    max_players: number // -1 = no limit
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

  const connectionStatus = ref<ConnectionStatus>('idle')
  // Incremented on every successful resume after a drop, so the UI can show "Reconnected"
  const reconnectCount = ref(0)
  const connectionNotices = ref<ConnectionNotice[]>([])
  let nextNoticeId = 0

  const role = computed<SessionRole>(() => (isHosting.value ? 'host' : 'player'))
  // Kept in memory too, so reconnecting works even when sessionStorage is unavailable
  let session: StoredSession | null = null
  let pendingJoinRoom = ''
  let retryAttempt = 0
  // True between losing an established connection and resuming it (drives "Reconnected")
  let recovering = false
  let retryTimer: ReturnType<typeof setTimeout> | undefined
  let watchdogTimer: ReturnType<typeof setInterval> | undefined
  let lastFrameAt = 0

  function host() {
    if (isConnecting.value) return
    isConnecting.value = true
    openSocket(baseUrl + '/host')
  }

  /** Join a party. `name` is the plain name the form checked (util/playerName.ts); the URL carries it
   * percent-encoded, and the backend decodes it once, then sends it plain in every message. */
  function join(roomId: string, name: string) {
    clientName.value = name
    pendingJoinRoom = roomId
    openSocket(baseUrl + `/join/${roomId}/${encodeURIComponent(name)}`)
  }

  /** Resume the session stored for this tab (after a reload). Returns false if there is none. */
  function resume(): boolean {
    const stored = session ?? loadSession(role.value)
    if (!stored) return false
    session = stored
    partyCode.value = stored.room
    clientName.value = stored.name
    connectionStatus.value = 'reconnecting'
    reconnectNow()
    return true
  }

  /** Forget the session (after a terminal state) and start over from a clean page. */
  function leaveSession(path: string) {
    endSession()
    window.location.assign(path)
  }

  function endSession() {
    session = null
    clearSession(role.value)
    clearTimeout(retryTimer)
  }

  function openSocket(url: string) {
    clearTimeout(retryTimer)
    discardSocket()
    const ws = new WebSocket(url)
    ws.binaryType = 'arraybuffer'
    websocket.value = ws
    setUpListeners(ws)
  }

  // Detach a socket without triggering the reconnect logic in its onclose
  function discardSocket() {
    const ws = websocket.value
    if (!ws) return
    ws.onopen = null
    ws.onmessage = null
    ws.onclose = null
    if (ws.readyState === WebSocket.CONNECTING || ws.readyState === WebSocket.OPEN) ws.close()
    websocket.value = null
    stopWatchdog()
  }

  function reconnectNow() {
    if (!session) return
    openSocket(`${baseUrl}/resume/${session.room}/${session.token}`)
  }

  function scheduleReconnect() {
    connectionStatus.value = 'reconnecting'
    recovering = true
    clearTimeout(retryTimer)
    const delay = RECONNECT_DELAYS_MS[Math.min(retryAttempt, RECONNECT_DELAYS_MS.length - 1)]
    retryAttempt++
    retryTimer = setTimeout(reconnectNow, delay)
  }

  function startWatchdog() {
    stopWatchdog()
    watchdogTimer = setInterval(() => {
      if (Date.now() - lastFrameAt > STALE_SOCKET_MS) dropDeadSocket()
    }, WATCHDOG_INTERVAL_MS)
  }

  function stopWatchdog() {
    clearInterval(watchdogTimer)
    watchdogTimer = undefined
  }

  // A socket can look OPEN while the network under it is gone (phone locked, Wi-Fi switch):
  // don't wait for the browser to notice, resume on a fresh socket right away
  function dropDeadSocket() {
    if (!session) return
    discardSocket()
    connectionStatus.value = 'reconnecting'
    recovering = true
    retryAttempt = 0
    reconnectNow()
  }

  function checkConnection() {
    if (!session) return
    if (connectionStatus.value !== 'open' && connectionStatus.value !== 'reconnecting') return
    const ws = websocket.value
    const dead =
      !ws ||
      ws.readyState === WebSocket.CLOSING ||
      ws.readyState === WebSocket.CLOSED ||
      (ws.readyState === WebSocket.OPEN && Date.now() - lastFrameAt > STALE_SOCKET_MS)
    if (dead || connectionStatus.value === 'reconnecting') dropDeadSocket()
  }

  document.addEventListener('visibilitychange', () => {
    if (document.visibilityState === 'visible') checkConnection()
  })
  window.addEventListener('online', checkConnection)
  window.addEventListener('pagehide', () => {
    const ws = websocket.value
    if (!isHosting.value || !ws || ws.readyState !== WebSocket.OPEN) return
    ws.onclose = null
    ws.close(CLOSE_HOST_LEFT, 'host left')
  })

  function sendMessage(message: Uint8Array): boolean {
    if (websocket.value && websocket.value.readyState === WebSocket.OPEN) {
      websocket.value.send(message)
      return true
    }
    console.error('WebSocket is not open, message not sent.')
    return false
  }

  function setUpListeners(ws: WebSocket) {
    ws.onopen = () => {
      isConnecting.value = false
      lastFrameAt = Date.now()
      startWatchdog()
    }

    ws.onmessage = (event) => {
      lastFrameAt = Date.now()
      // The backend's heartbeat is an empty binary frame: it only feeds the watchdog
      if (!(event.data instanceof ArrayBuffer) || event.data.byteLength === 0) return
      handleMessage(new Uint8Array(event.data))
    }

    ws.onclose = (event) => {
      isConnecting.value = false
      stopWatchdog()
      console.log('WebSocket connection closed: ', event.code, event.reason)

      switch (event.code) {
        case CLOSE_PARTY_ENDED:
          endSession()
          connectionStatus.value = 'ended'
          return
        case CLOSE_SESSION_EXPIRED:
          endSession()
          connectionStatus.value = 'expired'
          return
        case CLOSE_SUPERSEDED:
          // This tab's session was resumed somewhere else; only reclaim it on request
          connectionStatus.value = 'superseded'
          return
      }

      if (session) {
        scheduleReconnect()
        return
      }

      // Never got a session (e.g. join rejected): tell the join form it failed
      listeners.value.forEach((listener) => listener(false))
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
        // In memory only: the host resumes after a lost connection, never after a reload
        session = {
          room: partyCode.value,
          token: hostPayload.sessionToken() || '',
          name: clientName.value
        }
        retryAttempt = 0
        connectionStatus.value = 'open'
        if (isHosting.value) {
          viewStore.setViewState(ViewState.PartyPrep, [])
        }
        break
      }
      case MessageType.Join: {
        const joinPayload = readUnion((t) => receivedMessage.payload(t), JoinPayloadType)
        if (joinPayload.success()) {
          viewStore.setViewState(ViewState.PartyPrep)
          session = {
            room: pendingJoinRoom,
            token: joinPayload.sessionToken() || '',
            name: clientName.value
          }
          saveSession('player', session)
          retryAttempt = 0
          connectionStatus.value = 'open'
        }
        listeners.value.forEach((listener) => listener(joinPayload.success()))
        break
      }
      case MessageType.Resume: {
        const resumePayload = readUnion((t) => receivedMessage.payload(t), ResumePayloadType)
        if (!resumePayload.success()) {
          endSession()
          connectionStatus.value = 'expired'
          break
        }
        partyCode.value = resumePayload.roomId().toString()
        // Only fill an empty view (page reload): after a short drop the current view is still
        // valid, and resetting it would remount the running minigame
        if (viewStore.viewState === ViewState.None) {
          if (resumePayload.isHost()) viewStore.setViewState(ViewState.PartyPrep, [])
          else viewStore.setViewState(ViewState.PartyPrep)
        }
        if (recovering) reconnectCount.value++
        recovering = false
        retryAttempt = 0
        connectionStatus.value = 'open'
        break
      }
      case MessageType.Connection: {
        const payload = readUnion((t) => receivedMessage.payload(t), ConnectionPayloadType)
        connectionNotices.value.push({
          id: nextNoticeId++,
          name: payload.name() || '',
          state: payload.state()
        })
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
              names.push({ name: payload.players(i)?.name() ?? '' })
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
              const setting = payload.minigames(i)
              if (!setting) continue

              minigames.push({
                name: setting.name() || '',
                enabled: setting.enabled(),
                min_players: setting.minPlayers(),
                max_players: setting.maxPlayers(),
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
                  minigame.min_players = found.min_players
                  minigame.max_players = found.max_players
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
                name: payload.leaderboard(i)?.name() ?? '',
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
              voteSkippedPlayers.push(submittedString)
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
    resume,
    leaveSession,
    connectionStatus,
    reconnectCount,
    connectionNotices,
    sendMessage,
    subscribe,
    partyCode,
    clientName,
    isHosting,
    isPaused,
    partyPrepSettings
  }
})
