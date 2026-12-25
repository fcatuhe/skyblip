#!/usr/bin/env bash
set -euo pipefail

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

install_west() {
  [ -x "$west" ] && return
  echo "== creating the build virtualenv"
  python3 -m venv "$workspace/.venv"
  "$python" -m pip install --quiet --upgrade pip west
}

wants_espressif() { grep -qs -- '- hal_espressif$' "$workspace/firmware/west.yml"; }

needs_espressif() {
  wants_espressif || return 1
  local p
  for p in "${products[@]}"; do
    if grep -qs '^skyblip_product_board(.*esp32' "$workspace/firmware/products/$p/CMakeLists.txt" 2>/dev/null; then
      return 0
    fi
  done
  return 1
}

fetch_espressif_blobs() {
  local module_yml=$workspace/modules/hal/espressif/zephyr/module.yml
  local stamp=$workspace/.west/skyblip-espressif-blobs.sha256 hash="" attempt
  if [ -f "$module_yml" ]; then
    hash=$(sha256sum "$module_yml" | cut -d' ' -f1)
    if [ "${SKYBLIP_UPDATE:-0}" != 1 ] && [ "$(cat "$stamp" 2>/dev/null)" = "$hash" ]; then return 0; fi
  fi
  for attempt in 1 2 3 4 5; do
    if (cd "$workspace" && "$west" blobs fetch hal_espressif); then
      if [ -n "$hash" ]; then echo "$hash" > "$stamp"; fi
      return 0
    fi
    [ "$attempt" -lt 5 ] || return 1
    echo "west blobs fetch failed (attempt $attempt/5), retrying..." >&2
    sleep $((attempt * 3))
  done
}

update_workspace() {
  [ -d "$workspace/.west" ] || "$west" init -l "$workspace/firmware"
  local stamp=$workspace/.west/skyblip-manifest.sha256 manifest
  manifest=$(sha256sum "$workspace/firmware/west.yml" | cut -d' ' -f1)
  if [ "${SKYBLIP_UPDATE:-0}" = 1 ] || [ "$(cat "$stamp" 2>/dev/null)" != "$manifest" ]; then
    echo "== west update (long on a first run: it clones Zephyr and its modules)"
    (cd "$workspace" && "$west" update --narrow --fetch-opt=--depth=1)
    local requirements=(-r "$workspace/zephyr/scripts/requirements-base.txt"
                        -r "$workspace/bootloader/mcuboot/scripts/requirements.txt")
    if wants_espressif; then
      requirements+=(-r "$workspace/modules/hal/espressif/zephyr/requirements.txt")
    fi
    "$python" -m pip install --quiet "${requirements[@]}"
    echo "$manifest" > "$stamp"
  fi
  if needs_espressif; then fetch_espressif_blobs; fi
}

install_sdk() {
  local version sdk_dir host release downloads minimal toolchain archive pins
  local toolchains=(arm-zephyr-eabi) missing=() archives=()
  version=$(cat "$workspace/zephyr/SDK_VERSION")
  sdk_dir=$sdk_base/zephyr-sdk-$version
  if needs_espressif; then toolchains+=(xtensa-espressif_esp32s3_zephyr-elf); fi
  for toolchain in "${toolchains[@]}"; do
    [ -x "$sdk_dir/gnu/$toolchain/bin/$toolchain-gcc" ] || missing+=("$toolchain")
  done
  if [ ${#missing[@]} -eq 0 ]; then return; fi

  echo "== installing the Zephyr SDK $version (${missing[*]}) into $sdk_base"
  host=linux-$(uname -m)
  release=https://github.com/zephyrproject-rtos/sdk-ng/releases/download/v$version
  minimal=zephyr-sdk-${version}_${host}_minimal.tar.xz
  pins=$workspace/firmware/zephyr-sdk.sha256
  downloads=$workspace/.sdk-downloads
  [ -d "$sdk_dir" ] || archives+=("$minimal")
  for toolchain in "${missing[@]}"; do archives+=("toolchain_gnu_${host}_$toolchain.tar.xz"); done
  rm -rf "$downloads" && mkdir -p "$downloads" "$sdk_base"
  for archive in "${archives[@]}"; do
    awk -v name="$archive" '$2 == name' "$pins" >> "$downloads/expected.sum"
  done
  [ "$(wc -l < "$downloads/expected.sum")" = ${#archives[@]} ] \
    || { echo "FAIL: $pins does not pin ${archives[*]} (update it for SDK $version)"; exit 1; }
  for archive in "${archives[@]}"; do
    curl -fL --progress-bar -o "$downloads/$archive" "$release/$archive"
  done
  (cd "$downloads" && sha256sum -c expected.sum)

  [ -d "$sdk_dir" ] || tar -xf "$downloads/$minimal" -C "$sdk_base"
  mkdir -p "$sdk_dir/gnu"
  for toolchain in "${missing[@]}"; do
    tar -xf "$downloads/toolchain_gnu_${host}_$toolchain.tar.xz" -C "$sdk_dir/gnu"
  done
  cmake -P "$sdk_dir/cmake/zephyr_sdk_export.cmake"
  rm -rf "$downloads"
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
checkout_ref
install_west
update_workspace
install_sdk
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
