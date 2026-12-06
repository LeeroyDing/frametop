#!/usr/bin/env bash
# Build ft-hands-ume (UmeFrame experimental hand-tracking backend) in the Frametop container
# into hands/umeframe/build/ft-hands-ume.
set -euo pipefail
root=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
"$root/scripts/sync.sh" >/dev/null
exec "$root/scripts/frame.sh" -C hands/umeframe 'make -s all && echo built build/ft-hands-ume'
