// Wire helpers for the chaos client: connections, envelope building and message reading.
// Everything here uses the generated FlatBuffers code in frontend/src/flatbuffers, so run
// `npm run build:macos` (or build:nix) first, from the same generation as the backend binary.
import * as flatbuffers from 'flatbuffers'
import {
  GameStatePayload,
  GameStateType,
  HostPayloadType,
  JoinPayloadType,
  LeaderboardHostSkipPayload,
  LeaderboardInformationPayload,
  LeaderboardPayload,
  LeaderboardPayloadType,
  LeaderboardType,
  Message,
  MessageType,
  MiniGamePayloadType,
  PartyPrepHostStartGamePayload,
  PartyPrepPayload,
  PartyPrepPayloadType,
  PartyPrepSettingsInformationPayload,
  PartyPrepSettingsMiniGamePayload,
  PartyPrepSettingsRoundsPayload,
  PartyPrepType,
  PausePayloadType,
  Payload,
  ResumePayloadType
} from '../../frontend/src/flatbuffers/messageClass.js'

// ---------------------------------------------------------------------------------------------
// Connections
// ---------------------------------------------------------------------------------------------

export interface Conn {
  label: string
  ws: WebSocket
  /** Set before we close the socket ourselves, or before an action that makes the server close it. */
  expectClose: boolean
  /** The close code once the socket has closed, undefined while open. */
  closeCode?: number
}

export type OnMessage = (message: Message) => void
export type OnUnexpectedClose = (conn: Conn, code: number) => void

/** Opens a socket and resolves once it is open. Rejects if the server refuses it. */
export function connect(
  url: string,
  label: string,
  onMessage: OnMessage,
  onUnexpectedClose: OnUnexpectedClose
): Promise<Conn> {
  return new Promise((resolve, reject) => {
    const ws = new WebSocket(url)
    ws.binaryType = 'arraybuffer'
    const conn: Conn = { label, ws, expectClose: false }
    let opened = false

    ws.addEventListener('open', () => {
      opened = true
      resolve(conn)
    })
    ws.addEventListener('message', (event: MessageEvent) => {
      const data = event.data as ArrayBuffer
      if (data.byteLength === 0) return // heartbeat frame
      onMessage(Message.getRootAsMessage(new flatbuffers.ByteBuffer(new Uint8Array(data))))
    })
    ws.addEventListener('close', (event: CloseEvent) => {
      conn.closeCode = event.code
      if (opened && !conn.expectClose) onUnexpectedClose(conn, event.code)
    })
    // Node's WebSocket fires only 'error' (no 'close') when the connection or upgrade fails.
    // After a successful open, an 'error' is followed by a 'close', which reports it.
    ws.addEventListener('error', () => {
      if (!opened) reject(new Error(`${label}: connection to ${url} was refused or the upgrade failed`))
    })
  })
}

export function send(conn: Conn, bytes: Uint8Array): boolean {
  if (conn.ws.readyState !== WebSocket.OPEN) return false
  conn.ws.send(bytes)
  return true
}

export function close(conn: Conn, code: number) {
  conn.expectClose = true
  if (conn.ws.readyState === WebSocket.OPEN || conn.ws.readyState === WebSocket.CONNECTING) {
    conn.ws.close(code)
  }
}

// ---------------------------------------------------------------------------------------------
// Building messages
// ---------------------------------------------------------------------------------------------

function finish(
  builder: flatbuffers.Builder,
  type: MessageType,
  payloadType: Payload,
  payload: flatbuffers.Offset
): Uint8Array {
  // No Message.createMessage: flatc doesn't generate it for a table with a table field (timer)
  Message.startMessage(builder)
  Message.addType(builder, type)
  Message.addPayloadType(builder, payloadType)
  Message.addPayload(builder, payload)
  builder.finish(Message.endMessage(builder))
  return builder.asUint8Array()
}

function partyPrep(
  type: PartyPrepType,
  payloadType: PartyPrepPayload,
  build: (b: flatbuffers.Builder) => flatbuffers.Offset
): Uint8Array {
  const builder = new flatbuffers.Builder()
  const inner = build(builder)
  const payload = PartyPrepPayloadType.createPartyPrepPayloadType(builder, type, payloadType, inner)
  return finish(builder, MessageType.PartyPrep, Payload.PartyPrepPayloadType, payload)
}

export function toggleMiniGame(name: string, enable: boolean): Uint8Array {
  return partyPrep(
    PartyPrepType.PartyPrepSettingsMiniGame,
    PartyPrepPayload.PartyPrepSettingsMiniGamePayload,
    (b) => {
      const nameOffset = b.createString(name)
      return PartyPrepSettingsMiniGamePayload.createPartyPrepSettingsMiniGamePayload(
        b,
        nameOffset,
        enable
      )
    }
  )
}

export function setRounds(rounds: number): Uint8Array {
  return partyPrep(
    PartyPrepType.PartyPrepSettingsRounds,
    PartyPrepPayload.PartyPrepSettingsRoundsPayload,
    (b) => PartyPrepSettingsRoundsPayload.createPartyPrepSettingsRoundsPayload(b, BigInt(rounds))
  )
}

export function startGame(): Uint8Array {
  return partyPrep(
    PartyPrepType.PartyPrepHostStartGame,
    PartyPrepPayload.PartyPrepHostStartGamePayload,
    (b) => PartyPrepHostStartGamePayload.createPartyPrepHostStartGamePayload(b, true)
  )
}

export function pause(paused: boolean): Uint8Array {
  const builder = new flatbuffers.Builder()
  const payload = PausePayloadType.createPausePayloadType(builder, paused)
  return finish(builder, MessageType.Pause, Payload.PausePayloadType, payload)
}

export function leaderboardHostSkip(): Uint8Array {
  const builder = new flatbuffers.Builder()
  const skip = LeaderboardHostSkipPayload.createLeaderboardHostSkipPayload(builder, true)
  const payload = LeaderboardPayloadType.createLeaderboardPayloadType(
    builder,
    LeaderboardType.LeaderboardHostSkip,
    LeaderboardPayload.LeaderboardHostSkipPayload,
    skip
  )
  return finish(builder, MessageType.Leaderboard, Payload.LeaderboardPayloadType, payload)
}

/**
 * A minigame input. The union tag is looked up by name from the GameStateType, so it can never
 * disagree with `gamestatetype` (most minigames would dereference a null payload if it did).
 */
export function miniGameInput(
  minigame: string,
  type: GameStateType,
  build: (b: flatbuffers.Builder) => flatbuffers.Offset
): Uint8Array {
  const tag = (GameStatePayload as unknown as Record<string, number>)[`${GameStateType[type]}Payload`]
  if (tag === undefined) throw new Error(`no GameStatePayload for GameStateType ${GameStateType[type]}`)

  const builder = new flatbuffers.Builder()
  const inner = build(builder)
  const name = builder.createString(minigame)
  // start/add/end, not the positional createMiniGamePayloadType: it changes whenever the wrapper
  // gets a field (round/max_rounds, which only the server fills), as frontend buildMiniGamePayload
  MiniGamePayloadType.startMiniGamePayloadType(builder)
  MiniGamePayloadType.addMinigame(builder, name)
  MiniGamePayloadType.addGamestatetype(builder, type)
  MiniGamePayloadType.addGamestatepayloadType(builder, tag)
  MiniGamePayloadType.addGamestatepayload(builder, inner)
  const payload = MiniGamePayloadType.endMiniGamePayloadType(builder)
  return finish(builder, MessageType.MiniGame, Payload.MiniGamePayloadType, payload)
}

// ---------------------------------------------------------------------------------------------
// Reading messages (each returns undefined when the message is something else)
// ---------------------------------------------------------------------------------------------

export function readHost(m: Message): { roomId: number; token: string } | undefined {
  if (m.type() !== MessageType.Host) return undefined
  const p: HostPayloadType = m.payload(new HostPayloadType())
  return { roomId: Number(p.roomId()), token: p.sessionToken() || '' }
}

export function readJoin(m: Message): { success: boolean; token: string } | undefined {
  if (m.type() !== MessageType.Join) return undefined
  const p: JoinPayloadType = m.payload(new JoinPayloadType())
  return { success: p.success(), token: p.sessionToken() || '' }
}

export function readResume(m: Message): { success: boolean } | undefined {
  if (m.type() !== MessageType.Resume) return undefined
  const p: ResumePayloadType = m.payload(new ResumePayloadType())
  return { success: p.success() }
}

export function readPause(m: Message): boolean | undefined {
  if (m.type() !== MessageType.Pause) return undefined
  const p: PausePayloadType = m.payload(new PausePayloadType())
  return p.pause()
}

/** The minigame keys (snake_case) the host may toggle, from SettingsInformation. */
export function readSettings(m: Message): string[] | undefined {
  if (m.type() !== MessageType.PartyPrep) return undefined
  const prep: PartyPrepPayloadType = m.payload(new PartyPrepPayloadType())
  if (prep.partypreptype() !== PartyPrepType.PartyPrepSettingsInformation) return undefined
  const p: PartyPrepSettingsInformationPayload = prep.partypreppayload(
    new PartyPrepSettingsInformationPayload()
  )
  const names: string[] = []
  for (let i = 0; i < p.minigamesLength(); i++) {
    const name = p.minigames(i)?.name()
    if (name) names.push(name)
  }
  return names
}

export function readLeaderboard(m: Message): { podium: boolean } | undefined {
  if (m.type() !== MessageType.Leaderboard) return undefined
  const lb: LeaderboardPayloadType = m.payload(new LeaderboardPayloadType())
  if (lb.leaderboardtype() !== LeaderboardType.LeaderboardInformation) return undefined
  const p: LeaderboardInformationPayload = lb.leaderboardpayload(new LeaderboardInformationPayload())
  return { podium: p.podium() }
}

export function readMiniGame(m: Message): MiniGamePayloadType | undefined {
  if (m.type() !== MessageType.MiniGame) return undefined
  return m.payload(new MiniGamePayloadType())
}
