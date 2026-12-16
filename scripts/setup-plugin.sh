#!/bin/sh
set -eu
cd "$(git rev-parse --show-toplevel)"
mkdir -p Plugins
if [ -e Plugins/L2Import ] || [ -L Plugins/L2Import ]; then
    echo "Keeping existing Plugins/L2Import. Compare it with Tools/L2Import before updating."
    exit 0
fi
cp -R Tools/L2Import Plugins/L2Import
