#!/bin/bash

SRC_DIR="$(dirname "$0")/src"
OUT_FILE="$(dirname "$0")/gifs/pngs.gif"
DURATION=5  # total GIF duration in seconds

# Glob into array — bash 3.2 compatible, handles spaces in filenames
files=( "$SRC_DIR"/*.png )

if [ ! -f "${files[0]}" ]; then
    echo "No PNG files found in $SRC_DIR"
    exit 1
fi

count=${#files[@]}
frame_duration=$(python3 -c "print(round($DURATION / $count, 4))")

echo "Found $count PNG files — ${frame_duration}s per frame (${DURATION}s total)"

# Build an ffconcat list (the only ffmpeg input format that handles per-frame
# durations cleanly for a still-image slideshow).
CONCAT=$(mktemp /tmp/gifframes.XXXXXX)
for f in "${files[@]}"; do
    printf "file '%s'\nduration %s\n" "$f" "$frame_duration" >> "$CONCAT"
done
# Duplicate the last entry so ffmpeg shows the final frame for its full duration.
printf "file '%s'\n" "${files[$((count-1))]}" >> "$CONCAT"

mkdir -p "$(dirname "$OUT_FILE")"
PALETTE=$(mktemp /tmp/gifpalette.XXXXXX.png)

# Pass 1: build palette from all frames
ffmpeg -y -f concat -safe 0 -i "$CONCAT" \
    -vf "scale=800:-1:flags=lanczos,palettegen=stats_mode=full" \
    "$PALETTE" 2>&1 | grep -E "^(Error)"

# Pass 2: render GIF using the palette
ffmpeg -y -f concat -safe 0 -i "$CONCAT" -i "$PALETTE" \
    -filter_complex "[0:v]scale=800:-1:flags=lanczos[x];[x][1:v]paletteuse=dither=bayer" \
    -loop 0 "$OUT_FILE" 2>&1 | grep -E "^(Error|Output|frame)"

rm "$CONCAT" "$PALETTE"
echo "Created: $OUT_FILE"
