import type { MiniGamePayloadType } from '@/flatbuffers/messageClass'
import { RPSBracketHostPayload } from '@/flatbuffers/messageClass'
import type { RpsBracketHostData } from './RpsBracketModels'
import { readPayload } from '@/util/readPayload'

export function parseRpsBracketHostPayload(data: MiniGamePayloadType): RpsBracketHostData {
  const payload = readPayload(data, RPSBracketHostPayload)

  const matches = []
  for (let i = 0; i < payload.matchesLength(); i++) {
    const match = payload.matches(i)
    matches.push({
      left: { name: match?.player1() || '' },
      right: { name: match?.player2() || '' },
      winner: { name: match?.winner() || '' }
    })
  }

  return { matches }
}
