import type { MiniGamePayloadType } from '@/flatbuffers/mini-game-payload-type'
import { HighwayHustleHostPayload } from '@/flatbuffers/highway-hustle-host-payload'
import type {
  HighwayHustleData,
  HighwayHustleEntity,
  HighwayHustlePlayerData,
  HighwayHustleResult,
  HighwayHustleResultPair
} from './HighwayHustleModels'
import { HighwayHustlePlayerPayload } from '@/flatbuffers/highway-hustle-player-payload'
import { HighwayHustleResultPayload } from '@/flatbuffers/highway-hustle-result-payload'
import { readPayload } from '@/util/readPayload'

export function parseHighwayHustleHostPayload(data: MiniGamePayloadType): HighwayHustleData {
  const payload = readPayload(data, HighwayHustleHostPayload)

  const players: HighwayHustleEntity[] = []
  for (let i = 0; i < payload.entitiesLength(); i++) {
    const entity = payload.entities(i)
    if (!entity) continue
    players.push({
      id: decodeURI(entity.id() || ''),
      x: entity.xPos(),
      y: entity.yPos(),
      carType: entity.carType(),
      isDead: entity.isDead()
    })
  }

  const obstacles: HighwayHustleEntity[] = []
  for (let i = 0; i < payload.obstaclesLength(); i++) {
    const obstacle = payload.obstacles(i)
    if (!obstacle) continue
    obstacles.push({
      id: obstacle.id() || '',
      x: obstacle.xPos(),
      y: obstacle.yPos(),
      carType: obstacle.carType(),
      isDead: obstacle.isDead()
    })
  }

  return {
    players: players,
    obstacles: obstacles,
    distance: Number(payload.distance())
  }
}

export function parseHighwayHustlePlayerPayload(
  data: MiniGamePayloadType
): HighwayHustlePlayerData {
  const payload = readPayload(data, HighwayHustlePlayerPayload)

  return {
    score: Number(payload.score()),
    isDead: payload.isDead(),
    carType: payload.carType()
  }
}

export function parseHighwayHustleResultPayload(data: MiniGamePayloadType): HighwayHustleResult {
  const payload = readPayload(data, HighwayHustleResultPayload)

  const results: HighwayHustleResultPair[] = []
  for (let i = 0; i < payload.resultsLength(); i++) {
    const result = payload.results(i)
    if (!result) continue
    results.push({
      name: decodeURI(result.name() || ''),
      score: Number(result.score()),
      placement: Number(result.placement())
    })
  }

  results.sort((a, b) => a.placement - b.placement)

  return {
    results: results
  }
}
