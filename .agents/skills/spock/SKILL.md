---
name: spock
description: Write, check, and run `.spock` specs with `mode = drive` harnesses against real skyBlip C++ or JavaScript modules. Use when adding closed-loop spec-to-code verification for a stateful firmware class or server module, or when modifying files under `firmware/test/spock/` or `server/test/spock/`.
---

# Spock in skyBlip

Use Spock only for executable component state machines that carry a `test ... { mode = drive; }` block driving real production code. Multi-actor design protocols without a live code driver stay in TLA+ under `firmware/test/tla/` or `server/test/tla/` on `everystate` and weekly TLC.

`scripts/check_spock.rb` enforces this boundary in CI: every `.spock` file must pass `spock fmt --check`, declare at least one `mode = drive` test, pass `spock check`, and pass `spock test`.

## File layout

- Firmware suites live in `firmware/test/spock/`:
  - `<name>.spock`: typed state machine, invariants, and `test drive_<name> { model = ...; mode = drive; runtime = exec; entry = "<name>_driver"; ... }`
  - `<name>_driver.cpp`: thin stdio JSON-line harness including `driver.h` and the production header under test
  - `<name>_driver.sources` (optional): one relative `firmware/` `.cpp` path per line when the unit under test is not header-only
- Server suites live in `server/test/spock/`:
  - `<name>.spock`: typed state machine with `runtime = node; entry = "<name>_driver.mjs";`
  - `<name>_driver.mjs`: Node ESM stdio JSON-line harness importing the real module under `server/app/javascript/`

## Local run

```sh
ruby scripts/check_spock.rb ~/.cache/spock/spock firmware/test/spock
ruby scripts/check_spock.rb ~/.cache/spock/spock server/test/spock
```

To install the pinned v0.21.0 Linux arm64 binary into `~/.cache/spock/spock`:

```sh
mkdir -p ~/.cache/spock
curl -fsSL -o ~/.cache/spock/spock.tar.gz https://github.com/leostera/spock/releases/download/v0.21.0/spock-aarch64-unknown-linux-musl.tar.gz
echo "9f6770ac8f2036f5dc2661367d3854e2817a52d3cd92fa06dc5b78f63682258b  $HOME/.cache/spock/spock.tar.gz" | sha256sum -c -
tar -xzf ~/.cache/spock/spock.tar.gz -C ~/.cache/spock
rm -f ~/.cache/spock/spock.tar.gz
```

## Authoring rules

- Record independently observed post-state from the real implementation's public getters. Never echo model predictions.
- Keep `firmware/test/spock/*.cpp` and `*.h` formatted with `clang-format` and free of non-directive comments (`scripts/check_comments.rb`).
- Format every `.spock` file with `spock fmt` before committing.
- Keep state spaces finite with explicit bounds or small model constants, and add `symmetry` when entity atoms are interchangeable.
- Do not rely on `spock prove` as a CI gate; use finite `spock check` plus `spock test` (`mode = drive`).

## Drive wire protocol

`spock test` with `mode = drive` exchanges one JSON object per line over stdin and stdout:

```text
-> {"op":"reset","run":0,"seed":0,"faults":{}}
<- {"state":{...}}
-> {"op":"step","action":"State::action_name","args":[...]}
<- {"outcome":"took","state":{...},"saw":[]}
-> {"op":"quit"}
```

Replay any failing seed deterministically with `spock test <file> --test <name> --seed <N> --entry-bin <entry>=<bin>`.
