#!/bin/sh
set -eu
player=$1
ffmpeg=$2
python=$3
server_script=$4
poster=$5
if ! "$ffmpeg" -hide_banner -encoders 2>/dev/null | grep -q ' libx265 ' ||
	! "$ffmpeg" -hide_banner -encoders 2>/dev/null | grep -q ' eac3 '; then
	echo "HEVC/EAC3 encoders unavailable"
	exit 77
fi
dir=$(mktemp -d)
server=
cleanup() {
	if [ -n "$server" ]; then kill "$server" 2>/dev/null || true; wait "$server" 2>/dev/null || true; fi
	rm -f -- "$dir/movie.mkv" "$dir/subtitles.srt" "$dir/port"
	rmdir -- "$dir"
}
trap cleanup EXIT
printf '1\n00:00:00,000 --> 00:00:02,800\nLocal test subtitle\n' > "$dir/subtitles.srt"
"$ffmpeg" -v error -f lavfi -i 'testsrc2=size=1920x800:rate=24' \
	-f lavfi -i 'anullsrc=channel_layout=5.1:sample_rate=48000' -i "$dir/subtitles.srt" \
	-t 3 -c:v libx265 -preset ultrafast -crf 12 -x265-params 'pools=1:frame-threads=1:log-level=error' \
	-c:a eac3 -b:a 384k -c:s srt "$dir/movie.mkv"
"$python" "$server_script" "$dir/movie.mkv" "$dir/port" "$poster" &
server=$!
i=0
while [ ! -s "$dir/port" ] && [ "$i" -lt 100 ]; do sleep 0.1; i=$((i + 1)); done
test -s "$dir/port"
"$player" "http://127.0.0.1:$(cat "$dir/port")/movie.mkv"
