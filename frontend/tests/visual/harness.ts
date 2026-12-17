// The Playwright test object of the visual suite: each project (playwright.config.ts) names its
// device group, the browser context its devices share
import { test as base } from '@playwright/test'
import type { GroupId } from './devices'

export const test = base.extend<{ groupId: GroupId }>({
  groupId: ['host', { option: true }]
})
