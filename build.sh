#!/bin/bash
# Needs: gcc, ffmpeg, python3 with numpy + pillow
set -e -o pipefail
gcc -O3 -march=native -ffast-math -o flower flower.c -lm
export CODEH=$(python3 prep.py)
python3 music.py
enc() { ./flower $1 $2 2>/dev/null | ffmpeg -v error -y -f rawvideo -pix_fmt rgb24 -s 1080x1920 -r 30 -i - \
  -vf "scale=out_color_matrix=bt709:out_range=tv,format=yuv420p" -c:v libx264 -crf 17 -preset medium -threads 1 -maxrate 22M -bufsize 30M \
  -colorspace bt709 -color_primaries bt709 -color_trc bt709 t_$3.mp4 && mv t_$3.mp4 part$3.mp4; }
enc 0 265 1 & A=$!
enc 265 480 2 & B=$!
wait $A; wait $B
printf "file part1.mp4\nfile part2.mp4\n" > parts.txt
ffmpeg -v error -y -f concat -i parts.txt -i music.wav -map 0:v -map 1:a -c:v copy -c:a aac -b:a 192k -t 16 -movflags +faststart rose_animation.mp4
