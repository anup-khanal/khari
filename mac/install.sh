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
# The configurator is optional
for f in configurator.html Inter.ttf MaterialSymbolsRounded.ttf; do
  if [[ -f $here/macropad/$f ]]; then cp $here/macropad/$f $hs_dir/macropad/; fi
done
if ! grep -q 'require("macropad")' $hs_dir/init.lua 2>/dev/null; then
  echo 'macropad = require("macropad")' >> $hs_dir/init.lua
fi
# Reload Hammerspoon (the hs tool doesn't return from a reload, so don't wait for it)
if [[ -x /Applications/Hammerspoon.app/Contents/Frameworks/hs/hs ]]; then
  (/Applications/Hammerspoon.app/Contents/Frameworks/hs/hs -c 'hs.reload()' >/dev/null 2>&1 &)
fi
echo "Installed. Edit ~/.hammerspoon/macropad/config.json, then choose \"Send layout to board again\" from खरी in the menu bar."
