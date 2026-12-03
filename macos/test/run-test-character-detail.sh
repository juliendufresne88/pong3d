#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
OUT="${TMPDIR:-/tmp}/test-character-detail"
swiftc -O -o "$OUT" \
  macos/test/test-character-detail.swift \
  macos/Sources/Pong3D/CharacterDetail.swift
"$OUT"
