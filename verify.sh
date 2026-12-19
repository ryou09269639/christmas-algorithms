#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
mkdir -p results
for src in src/*.cpp; do
    name=$(basename "$src" .cpp)
    "${CXX:-g++}" -std=c++17 -O2 "$src" -o "$tmp/$name"
    case "$name" in
        astra)
            "$tmp/astra" --test
            "$tmp/astra" --demo
            for t in 4320 4321; do
                echo "$t min"; "$tmp/astra" --result "$t" 0 YES YES
            done ;;
        opus)
            for h in 0 20; do
                echo "start +${h}h"; "$tmp/opus" --sim 200000 --start "$h"
            done ;;
        haiku) printf '1\n%.0s' {1..36} | "$tmp/haiku" ;;
        luna)
            for ans in YES NO PENDING; do
                echo "input: $ans"
                echo "1 1 0 YES YES $ans" | "$tmp/luna"
            done ;;
        *) "$tmp/$name" ;;
    esac > "$tmp/$name.txt"
    cp "$tmp/$name.txt" "results/$name.txt"
    echo "OK $name"
done
grep -q '^SUCCESS' results/astra.txt
grep -q '^LATE' results/astra.txt
grep -q '^29h confess A' results/haiku.txt
grep -q '^rumor=1 84.15%' results/neon.txt
grep -q '^remaining: 0 yen' results/glm.txt
