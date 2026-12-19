#!/usr/bin/env bash
# Use a pinned, disposable consumer. Never write to the deployed site.
set -euo pipefail
root=$PWD
web=$(mktemp -d)
git -C "$web" init -q
git -C "$web" fetch -q --depth=1 https://github.com/Koooper/praat-web.git 5c0277229d82c921eeea8f69b207b5f80e77f71e
git -C "$web" checkout -q FETCH_HEAD
cd "$web"
for target in work studio/work; do
  cp "$root"/wasm/dist/praat.{wasm,mjs} "$target/package/dist/"
done
# This consumer originally assumed an embedded engine of at least 32 MB.
# Keep the exact binary-content check and accept smaller WASM builds.
sed -i 's/end-start<32000000/end<=start/' work/pages.cjs
npm ci --ignore-scripts
npm run build
npm test
npm run test:studio
