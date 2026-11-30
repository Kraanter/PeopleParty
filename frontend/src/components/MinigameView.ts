import type { MiniGamePayloadType } from '@/flatbuffers/messageClass'

// The contract every minigame HostView.vue/PlayerView.vue exposes to GameManager.vue, which
// forwards each incoming MiniGamePayloadType to update(). Expose it with
// `defineExpose({ update } satisfies MinigameView)` — `satisfies` rather than
// `defineExpose<MinigameView>` so dev-only `__dev*` hooks spread into the same object stay typed
// for the harness routes.
export interface MinigameView {
  update: (data: MiniGamePayloadType) => void
}
