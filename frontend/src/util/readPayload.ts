import type { MiniGamePayloadType } from '@/flatbuffers/messageClass'

// Generated FlatBuffer union accessors (gamestatepayload(), payload(), partypreppayload(), ...)
// are typed `(obj: any) => any`, so annotating their result is only decorative. These helpers
// infer the returned type from the constructor instead. Constrained on `bb_pos` rather than
// `flatbuffers.Table`, whose non-nullable `bb` doesn't match the generated classes'
// `bb: ByteBuffer | null`.
type FlatBufferTable = { bb_pos: number }

// Reads any FlatBuffer union field into a fresh `Ctor` instance, e.g.
// `readUnion((t) => message.payload(t), HostPayloadType)`. Throws if the union field is absent —
// every caller would otherwise crash on its first accessor call anyway. Does not check the union's
// type discriminator: dispatch on the message's own type field before calling this.
export function readUnion<T extends FlatBufferTable>(
  read: (target: T) => unknown,
  Ctor: new () => T
): T {
  const target = new Ctor()
  if (read(target) === null) throw new Error(`Missing FlatBuffer union payload (${Ctor.name})`)
  return target
}

// The common case: a minigame's payload, e.g. `readPayload(data, ShellShuffleHostPayload)`.
export function readPayload<T extends FlatBufferTable>(
  data: MiniGamePayloadType,
  Ctor: new () => T
): T {
  return readUnion((target) => data.gamestatepayload(target), Ctor)
}
