import readline from 'node:readline';
import { GROUP, ID, OP, SmpClient, packet, parseHeader } from '#skyblip/smp';

let client;
let runId = 0;
let lastHeader;
let inFlight;
let steps;
let nextSeq;
let partialBuffered;
let resolvedCount;
let rejectedCount;
let wrongSeqAccepted;

function resetState() {
  runId += 1;
  if (client) client.close(new Error('reset'));
  lastHeader = null;
  inFlight = false;
  steps = 0;
  nextSeq = 0;
  partialBuffered = false;
  resolvedCount = 0;
  rejectedCount = 0;
  wrongSeqAccepted = false;
  client = new SmpClient(async bytes => {
    lastHeader = parseHeader(bytes);
  });
}

function observe() {
  return {
    steps,
    in_flight: inFlight,
    expected_seq: lastHeader ? lastHeader.seq % 4 : 0,
    next_seq: nextSeq,
    partial_buffered: partialBuffered,
    resolved_count: resolvedCount,
    rejected_count: rejectedCount,
    wrong_seq_accepted: wrongSeqAccepted,
  };
}

const flush = () => new Promise(resolve => setTimeout(resolve, 0));

const rl = readline.createInterface({ input: process.stdin, crlfDelay: Infinity });
for await (const line of rl) {
  if (!line.trim()) continue;
  const msg = JSON.parse(line);
  if (msg.op === 'quit') {
    if (client) client.close(new Error('quit'));
    break;
  }
  if (msg.op === 'reset') {
    resetState();
    await flush();
    process.stdout.write(`${JSON.stringify({ state: observe() })}\n`);
    continue;
  }
  if (msg.op === 'step') {
    const action = msg.action.includes('::') ? msg.action.split('::').pop() : msg.action;
    steps += 1;
    if (action === 'send_request') {
      const id = runId;
      inFlight = true;
      nextSeq = (nextSeq + 1) % 4;
      client.request(OP.read, GROUP.os, ID.osParams).then(
        () => {
          if (id !== runId) return;
          inFlight = false;
          resolvedCount += 1;
        },
        () => {
          if (id !== runId) return;
          inFlight = false;
          rejectedCount += 1;
        },
      );
      await flush();
    } else if (action === 'deliver_matching_whole') {
      const reply = packet({ ...lastHeader, op: OP.readResponse, body: { buf_size: 512 } });
      client.receive(reply);
      await flush();
    } else if (action === 'deliver_matching_split') {
      const reply = packet({ ...lastHeader, op: OP.readResponse, body: { buf_size: 512 } });
      client.receive(reply.slice(0, 5));
      client.receive(reply.slice(5));
      await flush();
    } else if (action === 'deliver_wrong_seq') {
      const before = resolvedCount;
      const reply = packet({ ...lastHeader, op: OP.readResponse, seq: (lastHeader.seq + 1) & 0xff, body: { buf_size: 1 } });
      client.receive(reply);
      await flush();
      if (resolvedCount !== before) wrongSeqAccepted = true;
    } else if (action === 'deliver_error_rc') {
      const reply = packet({ ...lastHeader, op: OP.readResponse, body: { rc: 11 } });
      client.receive(reply);
      await flush();
    } else if (action === 'deliver_partial_only') {
      const reply = packet({ ...lastHeader, op: OP.readResponse, body: { buf_size: 512 } });
      client.receive(reply.slice(0, 4));
      partialBuffered = true;
      await flush();
    } else if (action === 'close_link') {
      client.close(new Error('closed'));
      partialBuffered = false;
      await flush();
    }
    process.stdout.write(`${JSON.stringify({ outcome: 'took', state: observe(), saw: [] })}\n`);
  }
}
