import { defineStore } from 'pinia'
import { computed, watch } from 'vue'
import { useRoute } from 'vue-router'

type ColorPalette = {
  primary: ColorRange
  secondary: ColorRange
  text: HexValue
}

type ColorRange = {
  light: HexValue
  base: HexValue
  dark: HexValue
}

type HexValue = {
  string: string
  number: number
}

const createHexValue = (hex: string): HexValue => ({
  string: hex,
  number: parseInt(hex.replace('#', ''), 16)
})

// The theme's colours. They live here, not in the stylesheet: the app reads them during setup,
// and WebKit can run the app before main.css applies, which left Naive UI with empty colours.
// main.ts writes them to the --color-* custom properties (applyPalette) before the app mounts;
// main.css's :root keeps the same values for the first paint.
export const PALETTE: ColorPalette = {
  primary: {
    base: createHexValue('#dc267f'),
    dark: createHexValue('#dc267f'),
    light: createHexValue('#f9a8d4')
  },
  secondary: {
    base: createHexValue('#ffcb05'),
    dark: createHexValue('#f5a51a'),
    light: createHexValue('#fef478')
  },
  text: createHexValue('#333333')
}

// Writes a palette to the --color-* custom properties that tailwind.config.js maps to its colours
export function applyPalette(palette: ColorPalette) {
  const style = document.documentElement.style
  style.setProperty('--color-primary', palette.primary.base.string)
  style.setProperty('--color-primary-dark', palette.primary.dark.string)
  style.setProperty('--color-primary-light', palette.primary.light.string)
  style.setProperty('--color-secondary', palette.secondary.base.string)
  style.setProperty('--color-secondary-dark', palette.secondary.dark.string)
  style.setProperty('--color-secondary-light', palette.secondary.light.string)
  style.setProperty('--color-text', palette.text.string)
}

export const useColorStore = defineStore('color', () => {
  const route = useRoute()

  const colorPalette = computed<ColorPalette>(() => {
    switch (route.name) {
      default:
        return PALETTE
    }
  })

  watch(colorPalette, () => applyPalette(colorPalette.value))

  return { colorPalette }
})
