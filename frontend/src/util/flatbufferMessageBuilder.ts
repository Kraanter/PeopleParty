import {
  GameStatePayload,
  GameStateType,
  Message,
  MessageType,
  MiniGamePayloadType,
  Payload
} from '@/flatbuffers/messageClass'
import * as flatbuffers from 'flatbuffers'

export const buildMessage = (
  builder: flatbuffers.Builder,
  miniGamePayload: number,
  messageType: MessageType,
  payloadType: Payload
) => {
  // start/add/end instead of Message.createMessage: flatc doesn't generate that helper for a table
  // with a table field (Message.timer), and these calls keep working when Message gets new fields
  Message.startMessage(builder)
  Message.addType(builder, messageType)
  Message.addPayloadType(builder, payloadType)
  Message.addPayload(builder, miniGamePayload)
  const message = Message.endMessage(builder)
  builder.finish(message)
  return builder.asUint8Array()
}

// The MiniGamePayloadType wrapper around a minigame input payload (build `payload` first). The
// union tag is derived from `type`: builder.sh names them X and XPayload from one list, so the pair
// can't mismatch (the backend's MiniGame::send<T> does the same). start/add/end instead of the
// positional createMiniGamePayloadType, so fields the server fills (round, max_rounds) and any
// future ones never break the callers.
export const buildMiniGamePayload = (
  builder: flatbuffers.Builder,
  minigame: string,
  type: GameStateType,
  payload: flatbuffers.Offset
): flatbuffers.Offset => {
  const tag = GameStatePayload[`${GameStateType[type]}Payload` as keyof typeof GameStatePayload]
  if (tag === undefined) {
    throw new Error(`no GameStatePayload for GameStateType ${GameStateType[type]}`)
  }
  const name = builder.createString(minigame)
  MiniGamePayloadType.startMiniGamePayloadType(builder)
  MiniGamePayloadType.addMinigame(builder, name)
  MiniGamePayloadType.addGamestatetype(builder, type)
  MiniGamePayloadType.addGamestatepayloadType(builder, tag)
  MiniGamePayloadType.addGamestatepayload(builder, payload)
  return MiniGamePayloadType.endMiniGamePayloadType(builder)
}
