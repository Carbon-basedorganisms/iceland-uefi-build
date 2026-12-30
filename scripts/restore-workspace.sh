#!/usr/bin/env bash
# Reconstructs the complete verified OnePlus Pad 3 Pro (OPD2513 / iceland)
# UniXNU macOS 27.3 workspace on any Linux/WSL2/macOS host from pins.json + overlays/.
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
WORK_DIR="${1:-$REPO_ROOT/workspace}"
CHECKOUTS_DIR="$WORK_DIR/checkouts"
mkdir -p "$CHECKOUTS_DIR" "$WORK_DIR/inputs"

clone_pinned() {
  local name="$1"
  local url="$2"
  local commit="$3"
  local dst="$CHECKOUTS_DIR/$name"
  if [[ -d "$dst/.git" ]]; then
    echo "== $name already exists at $dst, fetching $commit =="
    git -C "$dst" fetch --depth 1 origin "$commit" || true
  else
    echo "== Cloning $name ($url @ ${commit:0:12}) =="
    git clone --depth 1 "$url" "$dst"
    git -C "$dst" fetch --depth 1 origin "$commit" || true
  fi
  git -C "$dst" checkout "$commit" || true
  # Compatibility symlink at $WORK_DIR/<name> -> checkouts/<name> (if not already a real directory)
  if [[ ! -e "$WORK_DIR/$name" || -L "$WORK_DIR/$name" ]]; then
    ln -sfn "checkouts/$name" "$WORK_DIR/$name"
  fi
}

# Pinned 2026-12-27: UniXNU core 46e7331 (12-12, the last iceland patch-series pin; matches
# UniXNU-iceland ed9dc17c device packages/submodule APIs). Earlier 988d8aff core + ed9dc17c
# device packages caused link-time undefined symbols.
# UniXNU-iceland ed9dc17c (12-22), UniXNU-sheng 82b9ecf (12-25 v1.0.0 pin), sm8850-common
# Sunshineix 01dc053. Overlays are DELTA-ONLY (board.toml 200GiB LBAs, build fixes, QcomIris deps).
clone_pinned "UniXNU" "https://github.com/UniXNU/UniXNU.git" "45d3308c932cc32ee3b604900ed4e347a4ba59d1"
clone_pinned "UniXNU-iceland" "https://github.com/UniXNU/UniXNU-iceland.git" "f77b02bb8a6a51a25db03bb267cdb0e6402d2ca1"
git -C "$CHECKOUTS_DIR/UniXNU-iceland" submodule update --init --recursive --depth 1 || true
clone_pinned "UniXNU-sm8850-common" "https://github.com/Sunshineix/UniXNU-sm8850-common.git" "01dc053d5bc4a8590b4f66a65761bbb998de8066"
clone_pinned "uefi-iceland" "https://github.com/Project-Silicium/Mu-Silicium.git" "08427148f2f344615b0106922aefdfaea6f1269c"
if [[ "${SKIP_UEFI_SUBMODULES:-0}" != "1" ]]; then
  git -C "$CHECKOUTS_DIR/uefi-iceland" submodule update --init --depth 1 \
    Common/Mu Common/Mu_OEM_Sample Silicium-ACPI Silicon/Silicium/OpensslPkg/Library/OpensslLib/openssl
fi
clone_pinned "UniXNU-sheng" "https://github.com/UniXNU/UniXNU-sheng.git" "82b9ecf61bb4509fd69581cc8e160cc4a2e81272"
git -C "$CHECKOUTS_DIR/UniXNU-sheng" submodule update --init --depth 1 \
  drivers/Ath12kWifi drivers/ShengHidInput drivers/QcaBluetooth drivers/QcomDwc3 drivers/QcomIris drivers/QcomCamera || true
# Advance ONLY Ath12kWifi submodule to 247804bd (PR #28 scan-done/cache-updated + PR #31 workqueue recovery)
# while keeping UniXNU-sheng at 82b9ecf6 so all other drivers (Pogo/Touch/BT/USB/Iris) remain unchanged.
git -C "$CHECKOUTS_DIR/UniXNU-sheng/drivers/Ath12kWifi" fetch --depth 1 origin 247804bdb864f8ac7c7f3f105ed00954ebaae171
git -C "$CHECKOUTS_DIR/UniXNU-sheng/drivers/Ath12kWifi" checkout --detach 247804bdb864f8ac7c7f3f105ed00954ebaae171

echo "== Applying verified OPD2513 overlays =="
cp -a "$REPO_ROOT/overlays/UniXNU/." "$CHECKOUTS_DIR/UniXNU/"
cp -a "$REPO_ROOT/overlays/UniXNU-iceland/." "$CHECKOUTS_DIR/UniXNU-iceland/"
cp -a "$REPO_ROOT/overlays/UniXNU-sm8850-common/." "$CHECKOUTS_DIR/UniXNU-sm8850-common/"
cp -a "$REPO_ROOT/overlays/UniXNU-sheng/." "$CHECKOUTS_DIR/UniXNU-sheng/"
cp -a "$REPO_ROOT/overlays/uefi-iceland/." "$CHECKOUTS_DIR/uefi-iceland/"

echo ""
echo "Workspace restored at: $WORK_DIR (checkouts in $CHECKOUTS_DIR)"
echo "Next verification commands:"
echo "  cd \"$CHECKOUTS_DIR/UniXNU\""
echo "  ./unixnu defconfig iceland_macos_defconfig -D ../UniXNU-iceland"
echo "  ./unixnu fetch && ./unixnu tree"
echo "  ./unixnu build package && ./unixnu build firmware --uefi ../uefi-iceland"
