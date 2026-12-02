#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Fetch the three JieLi AC79 SDK files the package needs (Apache-2.0, see LICENSING.md), not the whole SDK,
# and check them against the hashes build.py expects (AC79NN_SDK_V1.2.1_2023-12-13).
#   tools/get_sdk_files.sh [DEST]      (default: ~/fw-AC79_AIoT_SDK; then AC79_SDK=DEST)
set -e
DEST="${1:-$HOME/fw-AC79_AIoT_SDK}"
TAG=AC79NN_SDK_V1.2.1_2023-12-13
REL=cpu/wl82/tools
FILES="uboot.boot cfg_tool.bin cfg/eq_cfg_hw.bin"

sha_of() {   # expected sha256 of a file, read from tools/build.py (one source of truth)
    python3 - "$1" "$(dirname "$0")/build.py" <<'PY'
import re, sys
src = open(sys.argv[2]).read()
m = re.search(r'"%s":\s*"([0-9a-f]{64})"' % re.escape(sys.argv[1]), src)
print(m[1] if m else "")
PY
}
ok() { [ -f "$DEST/$REL/$1" ] && [ "$(sha256sum "$DEST/$REL/$1" | cut -d' ' -f1)" = "$(sha_of "$1")" ]; }
all_ok() { for f in $FILES; do ok "$f" || return 1; done; }

if all_ok; then echo "AC79_SDK=$DEST (already there)"; exit 0; fi

# 1. single files over HTTPS (gitee is JieLi's home; GitHub has a mirror)
for base in "https://gitee.com/Jieli-Tech/fw-AC79_AIoT_SDK/raw/$TAG" \
            "https://raw.githubusercontent.com/Jieli-Tech/fw-AC79_AIoT_SDK/$TAG"; do
    for f in $FILES; do
        ok "$f" && continue
        mkdir -p "$(dirname "$DEST/$REL/$f")"
        curl -fsSL --retry 3 -o "$DEST/$REL/$f" "$base/$REL/$f" 2>/dev/null || rm -f "$DEST/$REL/$f"
        ok "$f" || rm -f "$DEST/$REL/$f"
    done
    all_ok && break
done

# 2. a sparse, blob-less clone of just those paths
if ! all_ok; then
    tmp="$(mktemp -d)"
    git clone -q --depth 1 --filter=blob:none --sparse --branch "$TAG" \
        https://gitee.com/Jieli-Tech/fw-AC79_AIoT_SDK.git "$tmp/sdk"
    (cd "$tmp/sdk" && git sparse-checkout set --no-cone $(for f in $FILES; do printf '/%s/%s ' "$REL" "$f"; done))
    for f in $FILES; do
        mkdir -p "$(dirname "$DEST/$REL/$f")"
        cp "$tmp/sdk/$REL/$f" "$DEST/$REL/$f"
    done
    rm -rf "$tmp"
fi

for f in $FILES; do ok "$f" || { echo "get_sdk_files: $f does not match $TAG"; exit 1; }; done
echo "AC79_SDK=$DEST"
