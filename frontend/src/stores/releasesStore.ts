import { defineStore } from 'pinia'
import { ref } from 'vue'

export type Release = {
  tag_name: string
  date: Date
  body: string
}

// The subset of GitHub's release API response this store reads
interface GitHubRelease {
  tag_name: string
  published_at: string
  body: string
}

async function fetchJson<T>(url: string): Promise<T> {
  const response = await fetch(url)
  if (!response.ok) throw new Error(`GET ${url} failed: ${response.status}`)
  return response.json()
}

export const useReleasesStore = defineStore('releases', () => {
  const versionNumber = ref<string>('')
  const releases = ref<Release[]>([])

  async function getVersion() {
    try {
      const latest = await fetchJson<GitHubRelease>(
        'https://api.github.com/repos/Kraanter/PeopleParty/releases/latest'
      )
      let version: string = latest?.tag_name || ''
      if (version !== '') {
        if (window.location.host.includes('beta.') || window.location.host.includes('localhost')) {
          const newint = Number(version.split('.')[version.split('.').length - 1]) + 1
          version = version.split('.').slice(0, -1).join('.') + `.${newint}`
          version += '-beta'
        }
      }
      versionNumber.value = version
    } catch (error) {
      console.log(error)
    }
  }

  async function getReleases() {
    try {
      const data = await fetchJson<GitHubRelease[]>(
        'https://api.github.com/repos/Kraanter/PeopleParty/releases'
      )
      releases.value = data.map((release) => {
        return {
          tag_name: release.tag_name,
          date: new Date(release.published_at),
          body: release.body
        }
      })
    } catch (error) {
      console.log(error)
    }
  }

  getVersion()
  getReleases()

  return {
    versionNumber,
    releases
  }
})
