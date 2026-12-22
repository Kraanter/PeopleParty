<script setup lang="ts">
// The frame of every player page (docs/ui-requirements.md §4): a centred column at most 480 px wide
// on a tablet or a computer (H7), padded clear of the system bars when the page runs edge-to-edge
// (env(safe-area-inset-*), H8), and the rotate overlay for a landscape phone (H6). The app's
// background fills the screen and the bands around the column.
import RotateOverlay from '@/components/shared/RotateOverlay.vue'
</script>
<template>
  <div class="w-full h-full flex justify-center">
    <div
      class="relative w-full max-w-[480px] h-full min-h-0 flex flex-col pt-[env(safe-area-inset-top)] pr-[env(safe-area-inset-right)] pb-[env(safe-area-inset-bottom)] pl-[env(safe-area-inset-left)]"
    >
      <slot />
    </div>
    <RotateOverlay />
  </div>
</template>
