#!/usr/bin/env bash
# Use a pinned, disposable consumer. Never write to the deployed site.
set -euo pipefail
root=$PWD
web=$(mktemp -d)
git -C "$web" init -q
git -C "$web" fetch -q --depth=1 https://github.com/Koooper/praat-web.git f35e58f40cc98fcdd7f1bad5e437f9c1f44c8743
git -C "$web" checkout -q FETCH_HEAD
cd "$web"
for target in work studio/work; do
  cp "$root"/wasm/dist/praat.{wasm,mjs} "$target/package/dist/"
done
npm ci --ignore-scripts
npm run build
# Use the exact same generated vowel in native Praat and both WASM tracking modes.
node work/test-fasttrack-parity.mjs "$RUNNER_TEMP/native/praat_barren"
npm test
npm run test:studio
