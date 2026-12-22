<script setup lang="ts">
// "+M more": counts the players a host list doesn't show (docs/ui-requirements.md §3). It carries
// data-overflow-count, which the visual suite's H3 adds to the players it accounts for
defineProps<{ count: number }>()
</script>
<template>
  <span v-if="count > 0" :data-overflow-count="count"
    ><slot :count="count">+{{ count }} more</slot></span
  >
</template>
