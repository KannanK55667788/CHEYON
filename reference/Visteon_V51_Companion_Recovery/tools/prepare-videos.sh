#!/bin/sh
set -eu
[ "$#" = 3 ] || { echo 'Usage: prepare-videos.sh CAR_FILE TECHNOLOGY_FILE VISTEON_FILE'; exit 1; }
command -v ffmpeg >/dev/null || { echo 'Install ffmpeg first'; exit 1; }
mkdir -p videos
for name in car_showcase vehicle_technology visteon_showcase; do
  ffmpeg -hide_banner -n -i "$1" -vf 'scale=640:360:force_original_aspect_ratio=decrease,pad=640:360:(ow-iw)/2:(oh-ih)/2' -r 25 -c:v mpeg1video -b:v 1200k -pix_fmt yuv420p -an -f mpeg "videos/$name.mpg"
  shift
done
