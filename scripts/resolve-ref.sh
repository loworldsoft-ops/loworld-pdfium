#!/usr/bin/env bash
# 빌드할 PDFium 리비전을 정한다.
#   latest-branch : 가장 최근 chromium/NNNN 가지(크롬 출시 가지, 안정). 기본값
#   main          : main 맨 끝(가장 최신, 깨져 있을 수 있음)
#   그 밖         : 가지 이름 그대로(예: chromium/8206)
# 출력(GITHUB_OUTPUT 또는 표준 출력): branch, sha
set -euo pipefail
CHANNEL="${1:-latest-branch}"
REMOTE=https://pdfium.googlesource.com/pdfium
case "$CHANNEL" in
  latest-branch)
    BRANCH=$(git ls-remote "$REMOTE" 'refs/heads/chromium/*' \
      | sed -E 's#.*refs/heads/##' | grep -E '^chromium/[0-9]+$' | sort -t/ -k2 -n | tail -1)
    ;;
  main) BRANCH=main ;;
  *) BRANCH="$CHANNEL" ;;
esac
SHA=$(git ls-remote "$REMOTE" "refs/heads/$BRANCH" | cut -f1)
[[ -n "$SHA" ]] || { echo "가지를 찾지 못했다: $BRANCH" >&2; exit 1; }
OUT="${GITHUB_OUTPUT:-/dev/stdout}"
{ echo "branch=$BRANCH"; echo "sha=$SHA"; } >> "$OUT"
