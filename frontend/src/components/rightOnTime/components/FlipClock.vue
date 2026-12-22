<script setup lang="ts">
// A two-digit split-flap clock. Each digit is a card cut in half: the top half shows the next digit,
// the bottom half the current one, and a flap turns over between them (4° a frame). Each half clips
// its digit, by design (docs/ui-requirements.md: right_on_time's flip clock, owner 2026-12-18).
// Sized in rem, so the host scale fits it to every screen.
import { computed, onBeforeUnmount, reactive, watch } from 'vue'

const props = withDefaults(defineProps<{ number: number; innerColor?: string }>(), {
  innerColor: 'rgb(41 128 185)'
})

interface Digit {
  current: number
  degree: number
}

// The tens and the units
const digits = reactive<Digit[]>([
  { current: 0, degree: 0 },
  { current: 0, degree: 0 }
])
const frames = [0, 0]

const isFlipping = computed(() => digits.some((digit) => digit.degree > 0))

// While a flap turns, the clock shows the number before it: the flap uncovers the new one
const shown = computed(() => {
  const value = isFlipping.value ? props.number - 1 : props.number
  const text = Math.max(0, value).toString().padStart(2, '0')
  return digits.map((digit, index) => {
    const current = Number.parseInt(text[index])
    const next = current + 1 > 9 ? 0 : current + 1
    return {
      degree: digit.degree,
      current,
      next,
      // The tens' flap only turns when the units wrap around
      flips: index === 1 || props.number % 10 === 0
    }
  })
})

const innerStyle = computed(() => ({ background: props.innerColor }))

function flip(target: number, index: number) {
  const digit = digits[index]
  if (digit.degree < 180) {
    digit.degree += 4
    frames[index] = requestAnimationFrame(() => flip(target, index))
  } else {
    digit.degree = 0
    digit.current = target
  }
}

function update() {
  const text = props.number.toString().padStart(2, '0')
  digits.forEach((digit, index) => {
    const target = Number.parseInt(text[index])
    if (digit.current !== target) {
      cancelAnimationFrame(frames[index])
      frames[index] = requestAnimationFrame(() => flip(target, index))
    }
  })
}

watch(() => props.number, update, { immediate: true })
onBeforeUnmount(() => frames.forEach((frame) => cancelAnimationFrame(frame)))
</script>

<template>
  <div class="flex items-center justify-center gap-[0.3125rem]">
    <div v-for="(digit, index) in shown" :key="index" class="fc-digit">
      <div class="fc-card fc-up">
        <div class="fc-inner" :style="innerStyle">
          <div class="fc-content">{{ digit.next }}</div>
        </div>
      </div>
      <div class="fc-card fc-down">
        <div class="fc-inner" :style="innerStyle">
          <div class="fc-content">{{ digit.current }}</div>
        </div>
      </div>
      <div
        class="fc-card"
        :style="digit.flips ? { transform: `rotateX(-${digit.degree}deg)` } : undefined"
      >
        <div class="fc-inner" :style="innerStyle">
          <div class="fc-content">{{ digit.current }}</div>
        </div>
        <div class="fc-inner fc-back" :style="innerStyle">
          <div class="fc-content">{{ digit.next }}</div>
        </div>
      </div>
    </div>
  </div>
</template>

<!-- The flap's 3D turn: perspective, transform origins and hidden back faces, which Tailwind can't
     express. Scoped, with fc- names, so nothing leaks into other components -->
<style scoped>
.fc-digit {
  position: relative;
  width: 9.375rem;
  height: 14.0625rem;
  perspective: 25rem;
  border-radius: 0.25rem;
  box-shadow: 0 0.125rem 0.3125rem rgb(0 0 0 / 40%);
}

.fc-digit::after {
  content: '';
  position: absolute;
  left: 0;
  right: 0;
  height: 1px;
  background: rgb(0 0 0 / 70%);
  box-shadow: 0 1px 2px 0 rgb(0 0 0 / 40%);
  top: calc(50% - 1px);
}

.fc-card {
  position: absolute;
  width: 100%;
  height: 50%;
  border-radius: 0.25rem;
  font-size: 12.5rem;
  line-height: 15.625rem;
  text-align: center;
  transform-style: preserve-3d;
  transform-origin: 0% 100%;
}

.fc-inner {
  position: absolute;
  width: 100%;
  height: 100%;
  box-sizing: border-box;
  border-radius: 0.25rem 0.25rem 0 0;
  backface-visibility: hidden;
  overflow: hidden;
}

.fc-content {
  color: white;
  font-weight: bold;
  text-shadow: 1px 2px 2px rgb(34 40 49 / 30%);
  cursor: context-menu;
}

.fc-down {
  top: 50%;
}

.fc-down .fc-inner {
  border-radius: 0 0 0.25rem 0.25rem;
}

.fc-down .fc-content {
  transform: translateY(-45%);
}

.fc-back {
  transform: rotateY(180deg);
}

.fc-back .fc-content {
  transform-origin: 50% 45%;
  transform: rotate(180deg);
}
</style>
