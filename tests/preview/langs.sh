#!/bin/sh
# Draws every screen in one language (KAICANVAS_LANG), into build/lang-<id>/shots:
#   sh langs.sh de
# The preview fails if a translation doesn't fit (fitcheck.h). Japanese, Korean and
# Chinese need a font with them, as the console's own: KAICANVAS_CJK_JA, _KO and _ZH
# (or KAICANVAS_CJK_FONT for all), read only for the pictures; without one their
# letters draw as boxes and can't be measured.
set -e
id="$1"
case "$id" in
ja) font="${KAICANVAS_CJK_JA:-$KAICANVAS_CJK_FONT}" ;;
ko) font="${KAICANVAS_CJK_KO:-$KAICANVAS_CJK_FONT}" ;;
zh) font="${KAICANVAS_CJK_ZH:-$KAICANVAS_CJK_FONT}" ;;
*) font="" ;;
esac
dir="build/lang-$id"
mkdir -p "$dir"
rm -rf "$dir/home" "$dir/shots"
mkdir -p "$dir/home" "$dir/shots"
cd "$dir"
KAICANVAS_LANG="$id" KAICANVAS_CJK_FONT="$font" timeout 900 setarch "$(uname -m)" -R ../preview shots
python3 ../../topng.py shots
