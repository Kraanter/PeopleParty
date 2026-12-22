<script setup lang="ts">
// One player name, shown whole or truncated with an ellipsis, never clipped or wrapped
// (docs/ui-requirements.md §2). Its parent row is flex or grid with min-w-0 on the way down, so the
// name shrinks instead of pushing the row wider. dir="auto" lays out a right-to-left name correctly
withDefaults(defineProps<{ name: string; tag?: string }>(), { tag: 'span' })
</script>
<template>
  <component :is="tag" class="block truncate min-w-0" dir="auto" :title="name">{{
    name
  }}</component>
</template>
