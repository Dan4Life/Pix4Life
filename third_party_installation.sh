#!/usr/bin/env sh
set -eu

STB_DIR="src/third_party/stb"
STB_IMAGE_URL="https://raw.githubusercontent.com/nothings/stb/master/stb_image.h"
STB_WRITE_URL="https://raw.githubusercontent.com/nothings/stb/master/stb_image_write.h"

mkdir -p "$STB_DIR"

fetch() {
  url="$1"
  out="$2"

  if command -v curl >/dev/null 2>&1; then
    curl -fsSL "$url" -o "$out"
    return
  fi
  if command -v wget >/dev/null 2>&1; then
    wget -qO "$out" "$url"
    return
  fi

  python3 - <<PY
import urllib.request
urllib.request.urlretrieve("${url}", "${out}")
PY
}

if [ ! -f "$STB_DIR/stb_image.h" ]; then
  echo "Downloading stb_image.h..."
  fetch "$STB_IMAGE_URL" "$STB_DIR/stb_image.h"
fi

if [ ! -f "$STB_DIR/stb_image_write.h" ]; then
  echo "Downloading stb_image_write.h..."
  fetch "$STB_WRITE_URL" "$STB_DIR/stb_image_write.h"
fi

echo "Done. Headers installed under $STB_DIR"

