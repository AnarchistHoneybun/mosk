# Example layouts

Layouts to try, or to take ideas from. They aren't installed with mosk. To use one, copy it to your layouts folder:

```sh
mkdir -p ~/.config/mosk/layouts
cp examples/mpv-zathura.json ~/.config/mosk/layouts/
mosk --layout mpv-zathura
```

Then change it with `mosk edit mpv-zathura`, or in a text editor.

## mpv and Zathura

[`mpv-zathura.json`](mpv-zathura.json): for watching and reading with just a mouse.

<img src="screenshots/mpv-zathura.png" alt="A tall, narrow keyboard, three keys wide" width="216">

- One layout for two apps: mpv's keys at the top, the keys that both use in the middle, Zathura's at the bottom.
- Labels say what a key does, not which key it is: **Shot** is `S`.
- Gaps between the groups come from `y` values like 5.25.

The keys are the ones that mpv and Zathura use by default. If you have changed yours, change them here too.

## Text and shortcuts

[`text-and-shortcuts.json`](text-and-shortcuts.json): one of each kind of key.

<img src="screenshots/text-and-shortcuts.png" alt="A wide keyboard with text, shortcut and modifier keys" width="476">

- **Text:** `git status` or a whole sentence in one click. Without a `label`, the key shows its text. To also press Enter, add `"key": "KEY_ENTER"` to the action, or tick **Then press Enter** in the editor.
- **Shortcuts:** Copy is a `combo` of Ctrl and C.
- **Modifiers:** right-click Ctrl to arm it for the next key, twice to lock it.
- **Another layout:** ⌨ switches to the full keyboard.
