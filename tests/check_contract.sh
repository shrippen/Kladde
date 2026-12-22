#!/usr/bin/env bash
# Checks Kladde's calls (tests/contract.yaml) against the API description of a released HealthLog.
#
# Usage: tests/check_contract.sh oldest|newest
#   oldest: the first version Kladde supports; a problem is Kladde's.
#   newest: the latest release; a problem is a change Kladde has to follow.
# HealthLog's file is fetched, never kept here (PolyForm Noncommercial).
set -euo pipefail

REPO="MBombeck/HealthLog"

# OldestServer("1.50") in core/api.h is v1.50.0.
oldest() { sed -n 's/.*OldestServer("\([0-9]*\.[0-9]*\)").*/v\1.0/p' "$(dirname "$0")/../core/api.h"; }

case "${1:-}" in
    oldest) tag=$(oldest) ;;
    newest) tag=$(git ls-remote --tags --refs "https://github.com/$REPO" 'v*' | sed 's|.*refs/tags/||' \
                | grep -E '^v[0-9]+\.[0-9]+\.[0-9]+$' | sort -V | tail -1) ;;
    *) echo "usage: $0 oldest|newest" >&2; exit 2 ;;
esac

[ -n "$tag" ] || { echo "no version found for $1" >&2; exit 2; }

file=$(mktemp)
trap 'rm -f "$file"' EXIT
curl -fsSL --retry 3 -o "$file" "https://raw.githubusercontent.com/$REPO/$tag/docs/api/openapi.yaml"
python3 "$(dirname "$0")/check_contract.py" "$file"
