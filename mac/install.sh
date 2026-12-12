#!/bin/zsh
# Installs Khari (खरी), the touch pad helper, into Hammerspoon and reloads it.
# Your buttons (~/.hammerspoon/macropad/config.json) are kept; a first install
# starts from config.default.json.
set -e
here=${0:A:h}
hs_dir=$HOME/.hammerspoon
mkdir -p $hs_dir/macropad
cp $here/macropad.lua $hs_dir/macropad.lua
cp $here/macropad/config.default.json $hs_dir/macropad/
# The configurator (खरी > Configure… in the menu bar) and its fonts. The fonts come
# from tools/fonts/src in the repo, or from macropad/ in a release download.
cp $here/macropad/configurator.html $hs_dir/macropad/
for f in Inter.ttf MaterialSymbolsRounded.ttf; do
  for src in $here/macropad/$f $here/../tools/fonts/src/$f; do
    if [[ -f $src ]]; then cp $src $hs_dir/macropad/; break; fi
  done
done
# The "Next meeting" widget reads your calendar through a tiny background app, since
# macOS won't give Hammerspoon calendar access. Needs the Xcode command line tools.
if command -v swiftc >/dev/null; then
  app=$hs_dir/macropad/Khari\ Calendar.app
  mkdir -p $app/Contents/MacOS
  swiftc -O $here/macropad/calendar.swift -o $app/Contents/MacOS/khari-calendar
  cp $here/macropad/calendar-Info.plist $app/Contents/Info.plist
  codesign --force -s - $app >/dev/null 2>&1 || true
else
  echo "swiftc not found: the Next meeting widget needs it (xcode-select --install)."
fi
if ! grep -q 'require("macropad")' $hs_dir/init.lua 2>/dev/null; then
  echo 'macropad = require("macropad")' >> $hs_dir/init.lua
fi
# Reload Hammerspoon (the hs tool doesn't return from a reload, so don't wait for it)
if [[ -x /Applications/Hammerspoon.app/Contents/Frameworks/hs/hs ]]; then
  (/Applications/Hammerspoon.app/Contents/Frameworks/hs/hs -c 'hs.reload()' >/dev/null 2>&1 &)
fi
echo "Installed. Edit ~/.hammerspoon/macropad/config.json, then choose \"Send layout to board again\" from खरी in the menu bar."
