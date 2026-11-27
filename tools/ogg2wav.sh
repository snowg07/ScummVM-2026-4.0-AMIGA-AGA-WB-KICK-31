#!/bin/bash
# Converts the CD audio tracks of a game (track01.ogg, track2.mp3, ...) into
# uncompressed WAV files that the AGA port can play without decoding:
# a 68020 without FPU cannot decode Ogg Vorbis/MP3/FLAC in real time.
#
# Usage: ogg2wav.sh <game directory> [rate] [bits]
#   rate: 11025 (default, matches the Paula output) or 22050
#   bits: 8 (default, unsigned, smallest) or 16
# The original files are kept; trackNN.wav files are written next to them.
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
