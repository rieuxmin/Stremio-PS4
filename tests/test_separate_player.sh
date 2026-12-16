#!/bin/sh
set -eu
player=$1
ffmpeg=$2
dir=$(mktemp -d)
trap 'rm -f -- "$dir/mux.mp4" "$dir/video.mp4" "$dir/audio.m4a"; rmdir -- "$dir"' EXIT

"$ffmpeg" -v error -f lavfi -i 'testsrc2=size=320x180:rate=25' \
	-f lavfi -i 'sine=frequency=440:sample_rate=48000' -t 10 \
	-c:v mpeg4 -g 250 -c:a aac -movflags +faststart "$dir/mux.mp4"
"$ffmpeg" -v error -i "$dir/mux.mp4" -an -c copy "$dir/video.mp4"
"$ffmpeg" -v error -i "$dir/mux.mp4" -vn -c copy "$dir/audio.m4a"
"$player" "$dir/video.mp4" "$dir/audio.m4a" "$dir/mux.mp4"
