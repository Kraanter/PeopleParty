<script setup lang="ts">
// Covers a landscape phone with a "rotate your phone" message (owner decision, docs/ui-requirements.md
// §4, H6). CSS only: a landscape screen no taller than 500 px is a phone, so a tablet or a computer
// (a desktop joiner is 731 px tall or more) never sees it.
</script>
<template>
  <div
    data-rotate-overlay
    class="hidden [@media(orientation:landscape)_and_(max-height:500px)]:flex fixed inset-0 z-[60] flex-col items-center justify-center gap-4 bg-secondary text-center p-6"
  >
    <svg
      class="size-20 rotate-hint"
      viewBox="0 0 24 24"
      fill="none"
      stroke="currentColor"
      stroke-width="1.5"
      stroke-linecap="round"
      stroke-linejoin="round"
      aria-hidden="true"
    >
      <rect x="7" y="2" width="10" height="20" rx="2" />
      <path d="M11 18h2" />
    </svg>
    <p class="text-3xl font-bold">Rotate your phone</p>
    <p class="text-xl">People Party is played in portrait.</p>
  </div>
</template>
<style scoped>
.rotate-hint {
  animation: rotate-hint 2.4s ease-in-out infinite;
}
@keyframes rotate-hint {
  0%,
  30% {
    transform: rotate(90deg);
  }
  60%,
  100% {
    transform: rotate(0deg);
  }
}
</style>
