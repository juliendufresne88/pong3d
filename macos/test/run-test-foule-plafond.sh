#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
OUT="${TMPDIR:-/tmp}/test-foule-plafond"
swiftc -O -o "$OUT" \
  macos/test/test-foule-plafond-main.swift \
  macos/Sources/Pong3D/InstanceBudget.swift \
  macos/Sources/Pong3D/FouleCulture.swift \
  macos/Sources/Pong3D/FouleNod.swift \
  macos/Sources/Pong3D/pong-mac-m5-crowd-ceiling.swift \
  macos/Sources/Pong3D/pong-mac-m5-crowd-faces.swift \
  macos/Sources/Pong3D/pong-mac-m5-crowd-draw-latest.swift
"$OUT"
