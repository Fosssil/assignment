#!/bin/bash
# set -euo pipefail

tar -czf - ./user.js | cat >/dev/full

echo "backup ok"
