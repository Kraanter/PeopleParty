import { Message, MessageType, Payload } from '@/flatbuffers/messageClass'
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
