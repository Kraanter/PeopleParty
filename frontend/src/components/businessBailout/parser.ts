import { BusinessBailoutHostPayload } from '@/flatbuffers/business-bailout-host-payload'
import { BusinessBailoutPlayerPayload } from '@/flatbuffers/business-bailout-player-payload'
import { BusinessBailoutResultPayload } from '@/flatbuffers/business-bailout-result-payload'
import type { MiniGamePayloadType } from '@/flatbuffers/mini-game-payload-type'
import type { PointData } from 'pixi.js'
import { readPayload } from '@/util/readPayload'

export function parseBusinessBailoutPlayerPayload(payload: MiniGamePayloadType) {
  const bbpp = readPayload(payload, BusinessBailoutPlayerPayload)
  const value = bbpp.value()
  const locked = bbpp.locked()

  return {
    value,
    locked: !!locked
  }
}

export type BailedPlayer = {
  name: string
  time: number
  value: number
}

export interface BusinessBailoutHostData {
  points: PointData[]
  bailed_players: BailedPlayer[]
}

export function parseBusinessBailoutHostPayload(payload: MiniGamePayloadType) {
  const bbhp = readPayload(payload, BusinessBailoutHostPayload)
  const value = bbhp.value()
  const time = bbhp.time()
  const bailed_players: BailedPlayer[] = []
  for (let i = 0; i < bbhp.bailedPlayersLength(); i++) {
    const bailedPlayer = bbhp.bailedPlayers(i)
    if (!bailedPlayer) continue
    // Every player is listed; one who hasn't sold yet has value 0 (the backend's own "not sold"; a
    // sale at price 0 reads the same: docs/known-bugs.md, business_bailout "a sale at price 0 ...")
    const value = bailedPlayer.value()
    if (value <= 0) continue
    bailed_players.push({ name: bailedPlayer.name() || '', time: bailedPlayer.time(), value })
  }

  return {
    value,
    time,
    bailed_players,
    speedMultiplier: bbhp.speedMultiplier()
  }
}

export function parseBusinessBailoutResultPayload(payload: MiniGamePayloadType) {
  const bbhp = readPayload(payload, BusinessBailoutResultPayload)

  const newSubmittedPlayers: BailedPlayer[] = []
  for (let i = 0; i < bbhp.resultsLength(); i++) {
    const submittedString = bbhp.results(i)
    if (submittedString === null) continue
    newSubmittedPlayers.push({
      name: submittedString.name() || '',
      time: submittedString.time(),
      value: submittedString.value()
    })
  }

  return {
    submittedPlayers: newSubmittedPlayers
  }
}
