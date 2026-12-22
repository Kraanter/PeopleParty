<script setup lang="ts">
import { RouterView } from 'vue-router'
import Background from '@/components/BackgroundComponent.vue'
import {
  NConfigProvider,
  NMessageProvider,
  NModalProvider,
  type GlobalThemeOverrides
} from 'naive-ui'
import ConnectionStatus from '@/components/ConnectionStatus.vue'
import { useColorStore } from './stores/colorStore'
import { storeToRefs } from 'pinia'
import { computed } from 'vue'

const colorStore = useColorStore()
const { colorPalette } = storeToRefs(colorStore)

// Naive UI's sizes in rem instead of its px defaults (the same values at 16 px a rem), so they follow
// the host scale (html.host-scale, docs/ui-requirements.md §1): a card on a 4K TV is the 1080p card
// at twice the size. A phone page keeps 16 px a rem, so nothing changes there
const REM_SIZES = {
  fontSize: '0.875rem',
  fontSizeMini: '0.75rem',
  fontSizeTiny: '0.75rem',
  fontSizeSmall: '0.875rem',
  fontSizeMedium: '0.875rem',
  fontSizeLarge: '0.9375rem',
  fontSizeHuge: '1rem',
  heightMini: '1rem',
  heightTiny: '1.375rem',
  heightSmall: '1.75rem',
  heightMedium: '2.125rem',
  heightLarge: '2.5rem',
  heightHuge: '2.875rem'
}

const themeOverrides = computed<GlobalThemeOverrides>(() => ({
  common: {
    ...REM_SIZES,
    primaryColor: colorPalette.value.primary.base.string,
    primaryColorHover: colorPalette.value.primary.light.string,
    primaryColorPressed: colorPalette.value.primary.light.string,
    primaryColorSuppl: colorPalette.value.primary.dark.string,
    textColorBase: colorPalette.value.text.string
  },
  Card: {
    boxShadow: '0 0 0 0.1rem rgba(0, 0, 0, 1)',
    borderRadius: '2rem',
    paddingSmall: '0.75rem 1rem 0.75rem',
    paddingMedium: '1.1875rem 1.5rem 1.25rem',
    paddingLarge: '1.4375rem 2rem 1.5rem',
    paddingHuge: '1.6875rem 2.5rem 1.75rem',
    titleFontSizeSmall: '1rem',
    titleFontSizeMedium: '1.125rem',
    titleFontSizeLarge: '1.125rem',
    titleFontSizeHuge: '1.125rem',
    closeIconSize: '1.125rem',
    closeSize: '1.375rem'
  },
  Button: {
    iconSizeLarge: '1.7rem',
    borderRadiusLarge: '2rem'
  }
}))
</script>
<template>
  <!-- h-full: the provider renders the one wrapper div between #app and main -->
  <n-config-provider class="h-full" :theme-overrides="themeOverrides">
    <n-message-provider>
      <n-modal-provider>
        <main class="relative w-full h-full select-none font-kanit">
          <RouterView class="absolute z-10 w-full h-full p-2 sm:p-4" />

          <Background class="absolute w-full h-full top-0 left-0"></Background>
        </main>
        <ConnectionStatus />
      </n-modal-provider>
    </n-message-provider>
  </n-config-provider>
</template>
