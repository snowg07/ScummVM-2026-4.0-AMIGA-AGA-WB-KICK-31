#!/bin/bash
# CD audio tracks of a game (track01.ogg, track2.mp3, ...) to plain WAV, a
# 68020 without FPU can't decode Vorbis/MP3/FLAC in real time.
#
# usage: ogg2wav.sh <game dir> [rate] [bits]
#   rate  11025 (default, same as the Paula output) or 22050
#   bits  8 (default, unsigned, smallest) or 16
# needs ffmpeg.  Writes mono trackNN.wav next to the originals, which stay.
set -euo pipefail
DIR=${1:?game directory}
RATE=${2:-11025}
BITS=${3:-8}
CODEC=pcm_u8; [ "$BITS" = 16 ] && CODEC=pcm_s16le
command -v ffmpeg >/dev/null || { echo "ffmpeg is required"; exit 1; }
shopt -s nullglob nocaseglob
for f in "$DIR"/track*.ogg "$DIR"/track*.mp3 "$DIR"/track*.flac "$DIR"/track*.fla; do
	out="${f%.*}.wav"
	ffmpeg -loglevel error -y -i "$f" -ac 1 -ar "$RATE" -c:a "$CODEC" "$out"
	echo "$(basename "$f") -> $(basename "$out") ($(du -k "$out" | cut -f1) KB)"
done
