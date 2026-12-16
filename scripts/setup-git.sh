#!/bin/sh
set -eu
cd "$(git rev-parse --show-toplevel)"
git lfs install --local
git config --local filter.androidSecret.clean "sed '/^[[:space:]]*SecurityToken[[:space:]]*=/d'"
git config --local filter.androidSecret.smudge cat
git config --local filter.androidSecret.required true
