#!/bin/sh
# core/core.rs -> web/bot.wasm. Needs rustc with the wasm32-unknown-unknown target.
cd "$(dirname "$0")/.." && rustc --edition 2021 --crate-type cdylib --target wasm32-unknown-unknown -C opt-level=3 -C panic=abort -C strip=symbols \
 -C target-feature=+bulk-memory -C link-arg=-zstack-size=262144 -o web/bot.wasm core/core.rs && ls -l web/bot.wasm
