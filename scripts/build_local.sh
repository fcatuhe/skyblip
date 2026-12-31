#!/usr/bin/env bash
set -euo pipefail

mode=full
case "${1:-}" in
  --setup-only) mode=setup; shift ;;
  --skip-setup) mode=build; shift ;;
  --*) echo "FAIL: unknown option: $1" >&2; exit 2 ;;
esac

if [ $# -gt 0 ]; then products=("$@"); else products=(skyblip_go); fi

repo=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
ref=${SKYBLIP_REF:-main}
workspace=${SKYBLIP_WORKSPACE:-$HOME/.cache/skyblip/west}
key=${SKYBLIP_SIGNING_KEY:-$HOME/.config/skyblip/local-signing.pem}
west=$workspace/.venv/bin/west
python=$workspace/.venv/bin/python3
sdk_base=$HOME/.local/opt

require_host_tools() {
  local missing=()
  for tool in cmake ninja dtc gperf git python3 ruby; do
    command -v "$tool" >/dev/null || missing+=("$tool")
  done
  if [ ${#missing[@]} -gt 0 ]; then
    echo "FAIL: missing build tools: ${missing[*]}"
    echo "on Arch: sudo pacman -S --needed cmake ninja dtc gperf git python ruby"
    exit 1
  fi
}

checkout_ref() {
  local commit
  commit=$(git -C "$repo" rev-parse --verify "$ref^{commit}")
  if [ -e "$workspace/.git" ]; then
    git -C "$workspace" checkout --detach --force "$commit"
  else
    mkdir -p "$(dirname "$workspace")"
    git -C "$repo" worktree add --detach "$workspace" "$commit"
  fi
}

setup_workspace() {
  (cd "$workspace" && env -u SKYBLIP_SIGNING_KEY GITHUB_PATH= GITHUB_ENV= CCACHE_DIR= \
    SKYBLIP_VENV="$workspace/.venv" SKYBLIP_SDK_BASE="$sdk_base" \
    "$repo/scripts/setup_zephyr_ci.sh" build "${products[@]}")
}

create_signing_key() {
  [ -f "$key" ] && return
  mkdir -p "$(dirname "$key")"
  chmod 700 "$(dirname "$key")"
  echo "== generating a local signing key: $key"
  "$python" "$workspace/bootloader/mcuboot/scripts/imgtool.py" keygen -k "$key" -t ecdsa-p256
  chmod 600 "$key"
}

require_host_tools
if [ "$mode" = build ]; then
  test -e "$workspace/.git" && test -x "$west" && test -x "$python" \
    || { echo "FAIL: workspace $workspace is not set up; run with --setup-only first" >&2; exit 1; }
  checkout_ref
else
  checkout_ref
  setup_workspace
  if [ "$mode" = setup ]; then exit 0; fi
fi
create_signing_key

mkdir -p "$repo/builds"
for product in "${products[@]}"; do
  slug=${product//_/-}
  PATH=$workspace/.venv/bin:$PATH SKYBLIP_TREE=$workspace PYTHON=$python WEST=$west \
    "$repo/scripts/build_image.sh" "$product" "$key" "${SKYBLIP_PUBLIC_KEY:-}"
  cp "$workspace/firmware/build/out/$slug".* "$repo/builds/"
done

echo
for product in "${products[@]}"; do
  slug=${product//_/-}
  installer=$slug.uf2
  if [ -f "$workspace/firmware/build/image/$product/$slug.factory.bin" ]; then installer=$slug.factory.bin; fi
  echo "builds/$installer  <-  $(cut -d' ' -f2- "$repo/builds/$slug.version")"
done
