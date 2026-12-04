#!/bin/sh
# SPDX-License-Identifier: GPL-3.0
# FM1 Phase 2: licensed GPL-3.0, see LICENSE; third-party code and its licences: NOTICE.md.
# Installs ModFM2 2.51 (lower sound quality for less CPU; 4 Dec 2026) on an FM-1 connected to this Mac by USB.
#   sh /Users/josh/Documents/iClaude/Projects/FM1-Rack/install_modfm2-2.51.sh
# Put this script and fm1ph2-2.51.fwsc together in Projects/FM1-Rack first.
# Plug the FM-1 straight into the Mac (no hub), and quit anything else using MIDI (DAWs, browser MIDI tabs).
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
PKG="$HERE/fm1ph2-2.51.fwsc"
SUM=48b7d00b39b6eb3cb7712c08f76af632c184ab967215b534a4ef1958199ddefe
FM1BASE="$HOME/fm1-work/fm1-base"
REV=0a31f39f6cf4d263e34debda6ebf03375c799ffb   # the fm1-base this package was built with (both flash parts)

echo "== 1/4 checking the package"
[ -f "$PKG" ] || { echo "Can't find $PKG"; exit 1; }
[ "$(shasum -a 256 "$PKG" | cut -d' ' -f1)" = "$SUM" ] || { echo "fm1ph2-2.51.fwsc isn't the file that was built: stop: download it again"; exit 1; }
echo "   ok"

echo "== 2/4 the installer's MIDI library"
python3 -c "import mido, rtmidi" 2>/dev/null || python3 -m pip install --user mido python-rtmidi
echo "   ok"

echo "== 3/4 fm1-base's installer"
if [ ! -d "$FM1BASE/.git" ]; then
  mkdir -p "$(dirname "$FM1BASE")"
  git clone -q https://github.com/charlesvestal/fm1-base "$FM1BASE"
fi
git -C "$FM1BASE" checkout -q $REV 2>/dev/null || { git -C "$FM1BASE" fetch -q origin && git -C "$FM1BASE" checkout -q $REV; }
echo "   ok"

echo "== 4/4 looking for the FM-1"
cd "$FM1BASE"
python3 tools/fm1_install.py --info || {
  echo "The FM-1 wasn't found. Check: it's on, plugged straight into the Mac, nothing else has its MIDI port open. Then run this again."
  exit 1; }
echo
echo "Installing ModFM2 2.51. Don't unplug the FM-1 until this says it's done."
python3 tools/fm1_install.py "$PKG"
echo
echo "Done. Your saved user presets are kept."
echo "To try (nothing here has been run on an FM-1, seen or heard by a person yet):"
echo "  1. Presets 33-48 are the new classics (WARM PAD to NOISE SWEEP); 1-32 are as before. Play each; hold a chord hands-off to hear the movement, then turn K1 (MORPH) slowly end to end, then K2-K4. Mark them in the feedback form."
echo "  2. Visit each page while playing a chord: source, filter, delay, reverb, Clouds, LFO, Tides, Peaks, Func, AMP, Grids, chorus, Rings, the matrix."
echo "  3. On HOME and on two other pages hold OCT- and OCT+ together and note DRAW, LCD and FPS."
echo "  4. Note the CPU % (top strip), any crackle, and whether the buttons feel sluggish."
