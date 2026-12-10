#!/usr/bin/env bash
# رندر سه‌بعدی روی CPU → MP4
# استفاده:  ./make.sh [عرض] [ارتفاع] [fps] [ثانیه] [spp]
set -e
cd "$(dirname "$0")"

W=${1:-960}; H=${2:-540}; FPS=${3:-24}; DUR=${4:-8}; SPP=${5:-4}
FFMPEG=${FFMPEG:-$(node -e "try{console.log(require('@ffmpeg-installer/ffmpeg').path)}catch(e){console.log('ffmpeg')}")}

# ۱) کامپایل رندرر بومی (C + OpenMP) — بدون GPU و بدون کتابخانهٔ سه‌بعدی
gcc -O3 -march=native -fopenmp -ffast-math sdf.c -o sdf_render -lm

# ۲) رندر فریم‌ها و کدگذاری زنده
mkdir -p ../../out
./sdf_render "$W" "$H" "$FPS" "$DUR" 0 "$SPP" 0 \
  | "$FFMPEG" -y -f rawvideo -pix_fmt rgba -s "${W}x${H}" -r "$FPS" -i pipe:0 \
      -c:v libx264 -preset slow -crf 17 -pix_fmt yuv420p -movflags +faststart \
      ../../out/three.mp4

echo "✔ out/three.mp4"
