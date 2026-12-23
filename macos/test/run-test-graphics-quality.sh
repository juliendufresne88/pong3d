#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
python3 macos/test/test-graphics-quality.py
if command -v swiftc >/dev/null 2>&1; then
  OUT="${TMPDIR:-/tmp}/test-graphics-quality"
  swiftc -O -o "$OUT" \
    macos/test/test-graphics-quality.swift \
    macos/Sources/Pong3D/GraphicsQuality.swift \
    macos/Sources/Pong3D/pong-mac-m5-metal-ceiling.swift
  "$OUT" "$(pwd)"
fi
