export function settled() {}

export function serialQueue() {
  let tail = Promise.resolve();
  return operation => {
    const run = tail.then(operation);
    tail = run.then(settled, settled);
    return run;
  };
}

export function* chunks(bytes, size) {
  for (let at = 0; at < bytes.length; at += size) yield bytes.slice(at, at + size);
}

export function stageError(stage, error) {
  if (error && typeof error === 'object' && !('stage' in error)) {
    try {
      error.stage = stage;
    } catch {}
  }
  return error;
}

export function timed(stage, ms, work, label = 'Bluetooth') {
  let timer;
  const controller = new AbortController();
  const deadline = new Promise((_, reject) => {
    timer = setTimeout(() => {
      controller.abort();
      const error = new Error(`${label} timed out during ${stage}.`);
      error.name = 'TimeoutError';
      reject(stageError(stage, error));
    }, ms);
  });
  const attempt = Promise.resolve().then(() => work(controller.signal)).catch(error => {
    throw stageError(stage, error);
  });
  attempt.catch(settled);
  return Promise.race([attempt, deadline]).finally(() => clearTimeout(timer));
}

export function overheard(taps, key, link, entry) {
  if (link.closed) return;
  for (const listener of taps.get(key) ?? []) {
    try {
      listener(entry);
    } catch (error) {
      console.error('A tap failed on a frame, and the link carried on:', error);
    }
  }
}

export async function written(notify, endpoint, write) {
  try {
    return await write();
  } catch (error) {
    notify({ event: 'failed', endpoint, error });
    throw error;
  }
}
