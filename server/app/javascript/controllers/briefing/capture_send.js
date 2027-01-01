import { captureBlob, captureFilename, sendCapture } from "#skyblip/capture_upload"
import { sharedJournal } from "#skyblip/journal"
import { inSection } from "controllers/briefing/notices"
import { say } from "controllers/briefing/words"

const DOWNLOAD_REVOKE_MS = 60_000

export async function sendLastCapture(updater, { url, token, scores = {}, observations = {} }) {
  const fetched = await updater.fetchCapture()
  if (!fetched) return updater.state.notice ? null : { key: "empty" }
  return sendFetched(fetched, { url, token, scores, observations })
}

export async function downloadLastCapture(updater) {
  const fetched = await updater.fetchCapture()
  if (!fetched) return updater.state.notice ? null : { key: "empty" }
  const file = captureFilename(fetched.session)
  triggerDownload(file, captureBlob(fetched))
  return { key: "downloaded", good: true, values: { file } }
}

function triggerDownload(file, blob) {
  const url = URL.createObjectURL(blob)
  const link = Object.assign(document.createElement("a"), { href: url, download: file })
  document.body.append(link)
  link.click()
  link.remove()
  setTimeout(() => URL.revokeObjectURL(url), DOWNLOAD_REVOKE_MS)
}

export async function sendFetched(fetched, { url, token, scores = {}, observations = {}, key = "sent" }) {
  const journal = sharedJournal()
  try {
    await sendCapture({ url, fetched, browser: journal.browser, scores, observations, token })
    return { key, saved: true, good: key === "sent", values: { code: journal.supportCode } }
  } catch (error) {
    return { key: "not_sent", values: { detail: error.message } }
  }
}

export function drawSending({ progress, bar, text, message }, state, sending) {
  const fetching = state.fetching
  progress.hidden = !fetching
  if (fetching) {
    bar.max = fetching.total ?? 1
    bar.value = fetching.at
    text.textContent = say("capture.fetching", { at: fetching.at, total: fetching.total ?? "?" })
  }
  const unread = inSection(state.notice, "fetch", state) ? { key: "not_read", values: { detail: state.notice.key } } : null
  const said = fetching ? null : unread ?? sending
  message.hidden = !said
  message.textContent = said ? say(`capture.${said.key}`, said.values) : ""
  message.classList.toggle("is-good", said?.good === true)
}
