#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
OUT="${TMPDIR:-/tmp}/test-camera-corridor"
swiftc -O -o "$OUT" \
  macos/test/test-camera-corridor-main.swift \
  macos/Sources/Pong3D/CameraCorridor.swift
"$OUT"
