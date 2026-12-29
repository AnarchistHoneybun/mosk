<p align="center">
  <img src="data/mosk.svg" alt="mosk icon" width="128">
</p>

# mosk

My on-screen keyboard: a configurable one for KDE Plasma on Wayland. It stays above fullscreen windows, never takes focus, and fades when you're not using it.

## Build and run

Needs `qt6-base qt6-declarative layer-shell-qt libevdev libxkbcommon wayland cmake ninja`.

```sh
cmake -B build -G Ninja && cmake --build build
./build/mosk
```

To install it for your user, with a menu entry: `cmake --install build --prefix ~/.local`. The built-in layouts and themes are inside the program, so there are no other files to copy. Qt may print a "Failed to register with host portal" warning, installed or not. It is harmless.

mosk sends keys through `/dev/uinput`. If it says it can't open it, install `data/70-mosk-uinput.rules` to `/etc/udev/rules.d/` and log in again.

## Use

| To | Do |
|---|---|
| Type or hold a key | Left-click, or keep the button down |
| Type a key with Shift | Right-click it |
| Tap a modifier (Super opens the launcher) | Left-click it |
| Arm a modifier for the next key (Super, then L) | Right-click it |
| Lock a modifier for many keys (Ctrl, then + + +) | Right-click it twice; a third time turns it off |
| Switch layout | Click its name at the top, middle-click the tray icon, or use the tray menu |
| Click what's behind the keyboard | Click ⤓ at the top. Only that button works then; click it again to go back |
| Move, resize | Drag any empty space; drag the bottom-right corner |

`mosk --toggle` shows or hides the running keyboard. Bind it to a shortcut in System Settings. `mosk --click-through` does the same for click-through. See `mosk --help` for the rest.

**Start at login** in the tray menu starts mosk hidden in the tray; click the icon to show it. The entry, `~/.config/autostart/mosk.desktop`, points at the copy of mosk that you turned it on in. If you move that copy, turn it on again.

## Layouts

`mosk edit`, or **Edit layout…** in the tray menu, opens the layout editor. Drag keys to move them and their corners to resize them, and record what a key sends by pressing it on your real keyboard. The running keyboard changes when you save.

Each layout is a JSON file in `~/.config/mosk/layouts/`, which you can also edit by hand (**Open layout file** in the tray menu). A file with the same name as a built-in layout (`arrows`, `player`, `full`) replaces it. `mosk --check FILE` finds mistakes, in themes too.

- `name`
- `opacity`, `idleOpacity`: 0 to 1. Use the same value for both to keep it permanently transparent.
- `idleDelayMs`: how long after the pointer leaves it fades.
- `keys`: each has `x`, `y`, `w`, `h` in key widths, `label`, `shiftLabel` and an `action`:
  - `{"key": "KEY_LEFT"}`: names are from `/usr/include/linux/input-event-codes.h`
  - `{"combo": ["KEY_LEFTCTRL", "KEY_C"]}`
  - `{"text": "code ."}` types text on one line, using the current system layout. The file is plain text: no passwords.
  - `{"text": "git status", "key": "KEY_ENTER"}` types the text, then presses the key. A `combo` works too.
  - `{"layout": "full"}` or `{"layout": "next"}`

See [`examples`](examples/README.md) for more layouts, with screenshots.

## Themes

Pick one from **Theme** in the tray menu, or with `mosk --theme NAME`: `dark`, `light`, `contrast`, `clear` (no background, for video) or `system`, which follows your Plasma colors.

**Customize…** opens the current theme's file; for a built-in theme or `system`, it makes a copy first. The keyboard changes when you save. Themes are JSON files in `~/.config/mosk/themes/`:

- `background`, `key`, `text`, `accent` (pressed and armed keys): required. Colors are `#RRGGBB`, or `#AARRGGBB` with the opacity first.
- `border`, `keyBorder`, `mutedText`: worked out from the others if left out.
- `radius`: of the corners, 0 to 26.
- `name`

How see-through the keyboard is belongs to each layout, not to the theme.

## Tests

```sh
cmake --build build --target all fakeinput
ctest --test-dir build
for s in fullscreen drag full lock narrow editor mouse typing through theme tray; do tests/nested.sh $s & done; wait
```

`nested.sh` runs mosk in a headless KWin, so it doesn't touch your desktop. It needs `mpv`, `spectacle`, `ffmpeg`, `python-dbus`, `python-gobject` and `desktop-file-utils`.

## License

MIT, see [`LICENSE`](LICENSE). The two Wayland protocol files, `protocols/relative-pointer-unstable-v1.xml` and `tests/fake-input.xml`, have their own licenses, stated inside them.
