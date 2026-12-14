<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/logo/khari-on-dark.svg">
    <img src="docs/logo/khari-on-light.svg" alt="खरी" width="320">
  </picture>
</p>

# Khari (खरी)

*Khari (खरी) is Nepali for chalk.*

A wireless touch pad for your Mac, built on the Guition JC8048W550C: an ESP32-S3
board with a 5" 800×480 touch screen.

The board shows pages of buttons. A tap goes over Wi-Fi to a small
[Hammerspoon](https://www.hammerspoon.org) helper on your Mac, which runs the
action and sends state back. For example, the microphone button lights up while
you're muted.

![Main page](docs/screenshots/page1.png)

| Apps | Edit |
|---|---|
| ![Apps](docs/screenshots/page2.png) | ![Edit](docs/screenshots/page3.png) |
| **System** | **Widgets** |
| ![System](docs/screenshots/page4.png) | ![Widgets](docs/screenshots/page5.png) |

*Screenshots taken from the board itself (`tools/screenshot.py`).*

## What it does
- **Pages of up to 15 buttons.** Swipe left or right to change pages, or tap the dots.
- **Buttons can:**
  - open an app, showing its real icon
  - press a keyboard shortcut or a media key
  - type text
  - open a website
  - run a shell command
  - run an item from the Shortcuts app
  - use built-in Mac controls
- **Widgets:** live tiles, 1 to 3 buttons wide, for what's playing, your next meeting, today's meetings, CPU and memory, a timer, or the output of any shell command.
- **Toggles** for the mic and sound mute light up while they're on and follow changes you make on the Mac.
- **Header:** the time and date, the weather (from [Open-Meteo](https://open-meteo.com), no API key), and an optional logo.
- **Layout lives on the Mac.** Change buttons in the configurator app, or in a JSON file. You don't need to reflash the board.

```
board (LVGL) --tap--> ws://your-mac:8765/ws --> Hammerspoon --> keystroke / app / shell / Shortcut
             <--layout, state, time, weather, images--
```

## Setup

### 1. Mac helper
1. Install Hammerspoon: `brew install --cask hammerspoon`. Open it and grant
   **Accessibility** access, which it needs to send keystrokes.
2. Run `mac/install.sh`. It does three things:
   - copies the helper and the configurator into `~/.hammerspoon`
   - adds `macropad = require("macropad")` to `init.lua`
   - reloads Hammerspoon

   You should see "Khari is listening on port 8765", and **खरी** appears in the menu bar.
   If macOS asks whether to accept incoming connections, allow it.

### 2. Firmware
1. Copy `firmware/include/secrets.example.h` to `secrets.h`, which git ignores. Fill in:
   - your Wi-Fi name and password
   - `MAC_HOST`: your Mac's local hostname (System Settings > General > Sharing,
     ending in `.local`) or its IP address
2. Set `upload_port` in `firmware/platformio.ini` to your board's serial port, then flash it:
   ```
   cd firmware
   pio run -t upload
   pio device monitor
   ```
   Uploads run at 115200 baud and take about 2 minutes. Faster speeds hit serial noise on this board.

## Case

**[Download and print it on MakerWorld](https://makerworld.com/en/models/3815185-khari-jc8048w550c-5-esp32-s3-case-w-desk-stand)**: a case and desk stand where the glass sits flush in a thin rim,
the back tapers in, every port has an opening, and an open-frame stand holds it at 55°. All three parts print without
supports. Assembly notes and the editable OpenSCAD source are in [`case/`](case/README.md).

![Case on its stand](docs/case/assembled.png)

## Configurator
Choose **Configure…** from the खरी menu. It's a window that shows the board as it will look:

- Click a button to change what it does, its label, color, icon or picture.
- Click an empty spot to add a button, or add a widget.
- Drag buttons to rearrange them. Hold one at the board's edge, or over a page in the
  sidebar, to carry it to another page.
- Drag pages in the sidebar to reorder them; double-click one to rename it.
- **Save to board** writes `config.json` and sends the new layout right away.

![Configurator](docs/screenshots/configurator.png)

## Changing the buttons in config.json
The configurator edits this file, and you can also edit it by hand. The layout is in `~/.hammerspoon/macropad/config.json`. The first install copies it from
`mac/macropad/config.default.json`, and running `install.sh` again keeps your copy.
After editing it, choose **Send layout to board again** from the खरी menu.

```json
{
  "version": 1,
  "logo": "/path/to/logo.svg",
  "sleep_after": 5,
  "pages": [
    {
      "name": "Main",
      "buttons": [
        { "id": "mic", "label": "Microphone", "sub": "Live", "sub_active": "Muted",
          "icon": "mic", "icon_active": "mic_off", "color": "#FF453A",
          "action": { "type": "builtin", "name": "mic" } },
        { "id": "shot", "label": "Screenshot", "sub": "⇧⌘4", "icon": "screenshot_region",
          "color": "#5E5CE6", "action": { "type": "keys", "mods": ["cmd", "shift"], "key": "4" } },
        { "id": "app:Safari", "action": { "type": "app", "app": "Safari" } }
      ]
    }
  ]
}
```

**Button fields**
- `id`: unique on its page.
- `label`: the main text.
- `sub`: a small second line.
- `icon`: a [Material Symbols](https://fonts.google.com/icons) name. The list the board has is under "Icons and fonts" below.
- `color`: the tile color, as `"#RRGGBB"`.
- `image`: a path to a picture, shown large instead of the icon.
- `logo`: a picture shown at the top left of the header, up to 160×56. It can be SVG, PNG or anything else macOS can open.
- `sleep_after`: minutes without a touch before Khari's screen turns off (default 5; `0` never sleeps). A tap wakes it, and that tap doesn't press a button. Set it in the configurator with **Sleep after**.

**Actions**

| `type` | Fields | Does |
|---|---|---|
| `app` | `app` (name in /Applications) | Opens or focuses the app; the tile shows its icon |
| `keys` | `mods` (`cmd`, `shift`, `alt`, `ctrl`), `key` (`a`, `4`, `space`, `return`, `left`, `f5`, …) | Presses a shortcut |
| `media` | `key`: `PLAY`, `NEXT`, `PREVIOUS`, `SOUND_UP`, `SOUND_DOWN`, `MUTE`, `BRIGHTNESS_UP`, `BRIGHTNESS_DOWN` | Media and volume keys |
| `text` | `text` | Types the text |
| `url` | `url` | Opens a website |
| `shell` | `command` | Runs it in your login shell |
| `shortcut` | `name` | Runs an item from the Shortcuts app |
| `builtin` | `name`: `mic`, `sound` (toggles), `lock`, `display_sleep`, `sleep`, `dark_mode`, `mission_control`, `app_grid` (Apps / Launchpad), `reload`, `pad_sleep` (turns Khari's screen off until tapped) | Mac and pad controls |

Toggles (`mic`, `sound`) also take `sub_active` and `icon_active`, which show while they're on.

**Widgets**

A button whose action is `{"type": "widget", "kind": …}` is a live tile. `span` sets its width: 1, 2 or 3 buttons. A page holds 15 slots, and a widget uses as many as its width.

| `kind` | Fields | Shows | Tap |
|---|---|---|---|
| `now_playing` | | Song and artist from Music or Spotify, with a progress bar and album art when 2 wide | Play / pause |
| `meeting` | | Your next event today or tomorrow, and how soon it starts | Joins its Zoom, Meet, Teams or Webex link, or opens Calendar |
| `agenda` | | The rest of today's meetings, up to 3 lines with their times (and places when 3 wide) | Joins the current or next meeting's call, or opens Calendar |
| `stats` | | CPU, memory and battery | Opens Activity Monitor |
| `timer` | `minutes` (default 25) | A countdown; your Mac chimes when it ends | Start / stop |
| `custom` | `command`, `interval` (seconds, default 60), `tap` (optional command) | Your command's output: line 1 big, line 2 under it, line 3 a number from 0 to 100 for a bar. Or JSON: `{"value", "detail", "progress"}` | Runs `tap`, or refreshes |

`meeting` reads your calendar through *Khari Calendar.app*, a tiny background app that `install.sh` builds from `mac/macropad/calendar.swift` (it needs `swiftc` from the Xcode command line tools). macOS asks once to let it see your calendars. It's a separate app because macOS won't give Hammerspoon itself calendar access.

The meeting widgets see every account in the Calendar app. For **Teams / Outlook** meetings, add your work account in **System Settings > Internet Accounts > Microsoft Exchange**. If your company doesn't allow that, publish your calendar from Outlook on the web (**Settings > Calendar > Shared calendars > Publish a calendar**), copy the ICS link, and add it in Calendar with **File > New Calendar Subscription**. Teams links in an event make a tap join the call.

A custom widget that shows free disk space:

```json
{ "label": "Disk", "icon": "save", "span": 2,
  "action": { "type": "widget", "kind": "custom", "interval": 300,
    "command": "df -h /System/Volumes/Data | awk 'NR==2{print $4\" free\"; print \"of \"$2; sub(\"%\",\"\",$5); print $5}'" } }
```

## Protocol (JSON over WebSocket)
| Direction | Message |
|---|---|
| board → Mac | `{"type":"hello","device":"jc8048w550c","version":1}` on connect |
| board → Mac | `{"type":"press","id":"mic"}` |
| board → Mac | `{"type":"get_image","key":"app:Safari"}` |
| Mac → board | `{"type":"sleep"}`: turn the screen off until the next tap. |
| Mac → board | `{"type":"layout","pages":[…],"logo":"logo:/path","sleep_after":300,"also":[…]}`: the reply to hello. `sleep_after` is in seconds. `also` bundles the time, weather and button states. |
| Mac → board | `{"type":"state","states":{"mic":true}}` (lights buttons up) |
| Mac → board | `{"type":"image","key":…,"part":1,"parts":3,"data":…}`: base64 32-bit BMP, sent in parts because the board drops messages over 15 KB |
| Mac → board | `{"type":"widget","id":…,"title","icon","value","detail","progress","image","list"}`: live data for a widget tile; any field can be left out. `list` (lines separated by `\n`) shows up to 3 lines instead of the value |
| Mac → board | `{"type":"time",…}`, `{"type":"weather",…}`, `{"type":"toast","text":"…"}` |

## Screenshots and debugging
Over USB serial, at 115200 baud:
- `P` switches to the next page.
- `S` sends a screenshot.
- `H` prints refill stats since the last `H`: how many ran late, and the slowest as a share of the time allowed.
- `K` / `k` turns the cache preload on or off, for comparison.

To save every page as a PNG:
```
python3 tools/screenshot.py /dev/cu.usbserial-XXXX docs/screenshots --pages 4
```
Each screenshot takes about 70 seconds to transfer. Opening the port restarts the board.

## Notes on the display
The RGB panel streams its picture from PSRAM, and PSRAM is shared with everything
else. Heavy PSRAM traffic can make the picture jump or shift. What keeps it stable:
- The panel is fed from two small refill buffers in internal RAM, filled by an IRAM
  interrupt from our own PSRAM framebuffer. Refills are skipped while flash is busy.
- After each refill, the next rows are preloaded into the data cache, so the next refill
  copies from cache instead of waiting on PSRAM. Without this, refills ran late hundreds
  of times a minute and the screen showed doubled rows.
- LVGL renders into a 40-row buffer in internal RAM.
- The pixel clock runs at 14 MHz.
- The GDMA driver is linked into IRAM (`firmware/ld/sections.ld`).
- App icons are blended onto the tile color once, when they arrive, so redraws only copy them.

A loose USB cable can cause glitches that look like software bugs.

## Before you flash
Back up the board's original firmware first, to restore it later if you want:
```
esptool --chip esp32s3 -p /dev/cu.usbserial-XXXX -b 115200 read-flash 0 0x1000000 original_firmware_16MB.bin
```
To restore it, use `write-flash 0 original_firmware_16MB.bin`.

## Icons and fonts
- Icons: [Material Symbols Rounded](https://fonts.google.com/icons) (Apache 2.0), filled, weight 500.
- Text: [Inter](https://rsms.me/inter/) (SIL Open Font License), SemiBold and Medium.

The board has these icons:
mic, mic_off, headphones, volume_up, volume_down, volume_off, volume_mute, play_arrow, pause,
play_pause, skip_previous, skip_next, stop_circle, music_note, screenshot_region, photo_camera,
videocam, videocam_off, screen_share, search, lock, power_settings_new, bedtime, light_mode,
dark_mode, brightness_high, brightness_low, terminal, code, bug_report, rocket_launch, smart_toy,
auto_awesome, keyboard, keyboard_command_key, public, language, folder, mail, calendar_month, chat,
coffee, content_copy, content_paste, content_cut, undo, redo, save, find_in_page, edit, delete,
grid_view, apps, chevron_left, chevron_right, arrow_back, arrow_forward, refresh, download, upload,
cloud, settings, home, bolt, notifications, star, check, close, timer, lightbulb, thermostat.

To add one:
1. Find its name on fonts.google.com/icons.
2. Add it to `ICONS` in `tools/fonts/build_fonts.py`.
3. Run `uv run --with fonttools tools/fonts/build_fonts.py`.
4. Reflash the board.

## Ideas
- Bluetooth keyboard fallback for when the Mac helper isn't running.
- Pages that switch with the frontmost app (Hammerspoon `hs.application.watcher`).
- Show build or CI status on buttons.

## License
Khari is licensed under the [GNU General Public License v3.0](LICENSE).

Bundled third-party parts keep their own licenses:
- [esp32-smartdisplay](https://github.com/rzeldent/esp32-smartdisplay) in `firmware/lib/esp32_smartdisplay`: GPL-3.0, with local changes listed in its `PATCHED.md`.
- Material Symbols: Apache 2.0 (`tools/fonts/src/MaterialSymbols-LICENSE.txt`).
- Inter: SIL Open Font License (`tools/fonts/src/Inter-OFL.txt`).
