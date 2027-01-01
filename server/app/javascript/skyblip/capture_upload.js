import { ndjson } from '#skyblip/diagnostics';

export const NDJSON_TYPE = 'application/x-ndjson';

export function captureFilename(session) {
  return `diagnostics-${session.session}.ndjson`;
}

export function captureBlob(fetched) {
  return new Blob([ndjson(fetched.lines)], { type: NDJSON_TYPE });
}

export async function gzipped(text) {
  const stream = new Blob([text]).stream().pipeThrough(new CompressionStream('gzip'));
  return new Blob([await new Response(stream).arrayBuffer()], { type: 'application/gzip' });
}

export function profileOf(lines) {
  return lines.find(line => line.type === 'boot')?.profile ?? 'full';
}

export async function sendCapture({ url, fetched, browser, scores = {}, observations = {}, token = null, fetch = globalThis.fetch }) {
  const form = new FormData();
  const profile = profileOf(fetched.lines);
  form.append('capture[profile]', profile);
  if (profile === 'screen') {
    for (const [way, score] of Object.entries(scores)) form.append(`capture[scores][${way}]`, score);
    for (const [way, seen] of Object.entries(observations)) {
      for (const [question, answer] of Object.entries(seen)) {
        if (answer?.trim()) form.append(`capture[observations][${way}][${question}]`, answer.trim());
      }
    }
  }
  form.append('capture[body]', await gzipped(ndjson(fetched.lines)), `${captureFilename(fetched.session)}.gz`);
  const response = await fetch(url, {
    method: 'POST',
    credentials: 'same-origin',
    headers: { 'X-Briefing-Browser': browser, ...(token ? { 'X-CSRF-Token': token } : {}) },
    body: form,
  });
  if (!response.ok) throw new Error(`the server answered ${response.status}`);
  return response.json();
}
