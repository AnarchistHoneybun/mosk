#!/bin/bash
# Runs mosk in a headless KWin with its own D-Bus and settings, so it doesn't
# touch your desktop. Keys are logged, not sent. Usage: nested.sh SCENARIO
# Build first: cmake --build build --target all fakeinput
set -u
here=$(cd "$(dirname "$0")" && pwd)
bin=${BUILD_DIR:-$here/../build}

if [[ -z ${MOSK_NESTED:-} ]]; then
    out=$(mktemp -d "/tmp/mosk-test-$1.XXXX")
    export MOSK_NESTED=$out XDG_CONFIG_HOME=$out/config MOSK_SINK=log
    export KWIN_WAYLAND_NO_PERMISSION_CHECKS=1 KWIN_SCREENSHOT_NO_PERMISSION_CHECKS=1
    export QT_FORCE_STDERR_LOGGING=1 # Qt logs to the journal otherwise
    unset DISPLAY
    mkdir -p "$XDG_CONFIG_HOME"
    # Installed, so that the desktop portal can find mosk.desktop.
    cmake --install "$bin" --prefix "$out/prefix" >/dev/null
    export PATH=$out/prefix/bin:$PATH XDG_DATA_DIRS=$out/prefix/share:${XDG_DATA_DIRS:-/usr/local/share:/usr/share}
    timeout 50 dbus-run-session -- kwin_wayland --virtual --width 1280 --height 720 --no-lockscreen \
        --socket "$(basename "$out")" --exit-with-session "$here/nested.sh $1" >"$out/kwin.log" 2>&1
    # Services that D-Bus started for this run (portals, ksecretd) outlive it.
    for env in $(grep -lzxF "MOSK_NESTED=$out" /proc/[0-9]*/environ 2>/dev/null); do
        pid=${env//[^0-9]/}
        [[ $pid != "$$" && $pid != "$BASHPID" ]] && kill "$pid" 2>/dev/null
    done
    cat "$out/result" 2>/dev/null || echo "FAIL $1: no result"
    echo "files: $out"
    grep -q FAIL "$out/result" 2>/dev/null && exit 1
    [[ -s $out/result ]]
    exit
fi

out=$MOSK_NESTED
state=$XDG_CONFIG_HOME/mosk/state.ini
coproc fake { "$bin/fakeinput"; }
input() { echo "$@" done >&"${fake[1]}"; read -r -t 10 -u "${fake[0]}" _; }
wait_for() { for _ in $(seq "${tries:-60}"); do "$@" >/dev/null 2>&1 && return 0; sleep 0.1; done; return 1; }
check() { local name=$1; shift; if wait_for "$@"; then echo "ok   $name"; else echo "FAIL $name"; fi >>"$out/result"; }
keys() { [[ $(grep '^key' "$out/mosk.log" | cut -d' ' -f2- | tr '\n' ' ') == "$1 " ]]; }
shot() { QT_QPA_PLATFORM=wayland timeout 8 spectacle -b -n -f -o "$out/$1.png" >/dev/null 2>&1; }
pixel() { ffmpeg -v error -i "$out/$1.png" -vf "crop=1:1:$2:$3" -f rawvideo -pix_fmt rgb24 - | xxd -p; }
start_editor() { # and wait until it covers the black desktop
    "$bin/mosk" edit "$1" >"$out/edit.log" 2>&1 & edit=$!
    for _ in $(seq 10); do
        shot editor
        [[ $(pixel editor 600 500 2>/dev/null) == 212429 ]] && return
        sleep 0.3
    done
    echo "FAIL the editor didn't open" >>"$out/result"
}
start() {
    : >"$out/mosk.log"
    "$bin/mosk" "$@" >>"$out/mosk.log" 2>&1 & mosk=$! # appends, so that a test can empty the log
    wait_for "$bin/mosk" --list-layouts
    sleep 0.7 # for the window to appear
}

case $1 in
fullscreen) # clicks reach mosk, focus stays with fullscreen mpv, fades when idle
    mpv --no-config --fs --msg-level=all=debug --ao=null --loop 'av://lavfi:color=c=blue:s=1280x720:r=30' >"$out/mpv.log" 2>&1 & mpv=$!
    wait_for grep -q 'VO: \[' "$out/mpv.log"; sleep 1
    start
    input move:1208,608 down sleep:100 up
    check "click sends the arrow key" keys "KEY_RIGHT down KEY_RIGHT up"
    shot active
    input key:106
    check "mpv still has keyboard focus" grep -q 'Run command: seek' "$out/mpv.log"
    input move:300,300; sleep 3
    shot idle
    kill $mpv ;;
drag) # moving is exact, stops at the edge, and resizing keeps the corner
    start
    # The grip is empty space between the header's buttons.
    input move:1165,513 down
    for _ in $(seq 6); do input rel:-20,-10; done; input up
    check "drag moves by the pointer's distance" grep -q '^x=952$' "$state"
    check "and vertically" grep -q '^y=442$' "$state"
    # Clicking its keys at the new place shows that it is really there.
    input move:1088,548 down up
    check "the panel is where it was dropped" keys "KEY_RIGHT down KEY_RIGHT up"
    input move:1045,453 down rel:-1300,0 rel:300,0 up
    # The pointer stops at 0, then goes to 300: the panel is 93 left of it.
    check "the panel stays under the pointer after hitting an edge" grep -q '^x=207$' "$state"
    input move:372,577 down rel:78,52 up
    check "resizing changes the scale" grep -qE '^scale=1\.[45]' "$state"
    check "resizing keeps the top left corner" grep -q '^x=207$' "$state"
    # Twice without moving in between: the second press must land on the panel.
    # KWin says where the pointer is on the moved panel only when it moves again,
    # so end the drag in small steps, as a hand does.
    input move:300,453 down rel:36,18 sleep:30 rel:2,1 sleep:30 rel:2,1 up sleep:50 down rel:40,20 up
    check "it can be grabbed again at once" grep -q '^x=287$' "$state"
    shot resized ;;
narrow) # two keys wide: there is still room to grab it, and the buttons work
    mkdir -p "$XDG_CONFIG_HOME/mosk/layouts"
    echo '{"name": "A long name", "keys": [{"action": {"key": "KEY_A"}}, {"x": 1, "action": {"key": "KEY_B"}}]}' >"$XDG_CONFIG_HOME/mosk/layouts/small.json"
    start --layout small; shot small
    input move:1184,565 down rel:-100,-50 up
    check "a narrow panel can be moved" bash -c "grep -q '^x=1024$' '$state' && grep -q '^y=504$' '$state'"
    input move:1045,515 down up
    check "its name still switches the layout" bash -c "! grep -q '^layout=small$' '$state'" ;;
full) # modifiers, layout switching, hiding and the command line
    start --layout full
    input move:499,608 down:right up:right; shot armed
    input move:935,504 down up
    check "right-click Super, then L sends Super+L" keys "KEY_LEFTMETA down KEY_L down KEY_L up KEY_LEFTMETA up"
    input move:499,608 down up
    check "left-click Super taps it" keys "KEY_LEFTMETA down KEY_L down KEY_L up KEY_LEFTMETA up KEY_LEFTMETA down KEY_LEFTMETA up"
    input move:420,305 down up
    check "the header button switches the layout" grep -q '^layout=player$' "$state"
    "$bin/mosk" --layout nope 2>/dev/null && echo "FAIL unknown layout accepted" >>"$out/result"
    sleep 0.5; shot player
    "$bin/mosk" --toggle; "$bin/mosk" --toggle; "$bin/mosk" --quit
    check "--quit ends it" bash -c "! kill -0 $mosk" ;;
lock) # the screen locks while a key is down, so its release never arrives
    start --layout full
    blue() { (( 0x$(pixel "$1" 918 486 | cut -c5-6) > 0xa0 )); }
    input move:935,504 down; sleep 0.3; shot held
    check "the key is highlighted while it's held" blue held
    python3 "$here/fakelock.py"; sleep 0.3; shot locked
    check "locking releases the key" keys "KEY_L down KEY_L up"
    check "and its highlight" eval '! blue locked'
    input up move:499,608 down:right up:right down:right up:right move:935,504 down up down up
    check "a locked modifier applies to every key" bash -c "[[ \$(grep -c 'LEFTMETA down' $out/mosk.log) == 2 ]]"
    shot modifier ;;
editor) # recording from the keyboard, saving, and the running keyboard following
    start --layout arrows
    start_editor arrows
    ctrl() { input keydown:29 key:"$1" keyup:29; }
    ctrl 30; ctrl 19 # select all (→ is last), record
    input keydown:29 sleep:50 key:31 keyup:29 # Ctrl+S must be recorded, not save
    sleep 0.3; shot recorded
    ctrl 31                    # now save
    file=$XDG_CONFIG_HOME/mosk/layouts/arrows.json
    check "a shortcut is recorded and saved" grep -q '"combo": \["KEY_LEFTCTRL", "KEY_S"\]' "$file"
    sleep 0.5; shot saved
    input move:1208,608 down up
    check "the running keyboard uses the new layout" keys "KEY_LEFTCTRL down KEY_S down KEY_S up KEY_LEFTCTRL up"
    check "no QML errors" bash -c "! grep 'qrc:' '$out/edit.log' '$out/mosk.log'"
    sed 's/^/log  /' "$out/edit.log" >>"$out/result"
    kill $edit ;;
mouse) # editing with the mouse, in a copy of your own KDE theme
    cp ~/.config/kdeglobals "$XDG_CONFIG_HOME/" 2>/dev/null
    cp -r ~/.config/Kvantum "$XDG_CONFIG_HOME/" 2>/dev/null
    start --hide
    start_editor player
    file=$XDG_CONFIG_HOME/mosk/layouts/player.json
    # Drag Mute (2,0) two units right, make it wider, then add a key by double-click.
    input move:180,132 down rel:30,0 rel:50,3 rel:32,-3 up
    input move:314,152 down rel:20,0 rel:36,0 up
    sleep 0.3; shot dragged
    input keydown:29 key:31 keyup:29
    check "dragging moves the key and its corner resizes it" grep -q '"label": "Mute", "x": 4, "y": 0, "w": 2,' "$file"
    input move:460,300 down up down up; sleep 0.4; shot added
    input keydown:29 key:31 keyup:29; sleep 0.5; shot refused
    check "no QML errors" bash -c "! grep 'qrc:' '$out/edit.log' '$out/mosk.log'"
    kill $edit ;;
through) # click-through: clicks reach mpv, except on the button that ends it
    echo 'MBTN_RIGHT cycle pause' >"$out/input.conf"
    mpv --no-config --load-scripts=no --no-input-default-bindings --input-conf="$out/input.conf" --fs --msg-level=all=debug --ao=null --loop 'av://lavfi:color=c=blue:s=1280x720:r=30' >"$out/mpv.log" 2>&1 & mpv=$!
    wait_for grep -q 'VO: \[' "$out/mpv.log"; sleep 1
    pauses() { [[ $(grep -c 'Run command: cycle' "$out/mpv.log") == "$1" ]]; }
    start
    input move:1208,608 down:right up:right; sleep 0.3
    check "normally a click stays with the panel" pauses 0
    : >"$out/mosk.log"
    input move:1196,513 down up sleep:200; shot on
    input move:1208,608 down:right up:right down up
    check "with click-through on, it reaches mpv" pauses 1
    input move:300,300; sleep 3; shot idle
    input move:1100,513 down up
    check "the layout button is off too" grep -q '^layout=arrows$' "$state"
    input move:1196,513 down up sleep:200 move:1208,608 down up
    check "the button ends it" keys "KEY_RIGHT down KEY_RIGHT up"
    "$bin/mosk" --click-through; sleep 0.3
    input down:right up:right
    check "--click-through turns it on" pauses 2
    "$bin/mosk" --layout player; sleep 0.5; shot player
    "$bin/mosk" --toggle; "$bin/mosk" --click-through; sleep 0.7
    input move:640,200 move:1208,608 down:right up:right
    check "it works when the keyboard was hidden" pauses 3
    "$bin/mosk" --toggle; "$bin/mosk" --toggle; sleep 0.7
    "$bin/mosk" --layout arrows; sleep 0.5; : >"$out/mosk.log"
    input move:640,200 move:1208,608 down up
    check "hiding the keyboard ends it" keys "KEY_RIGHT down KEY_RIGHT up"
    check "no QML errors" bash -c "! grep 'qrc:' '$out/mosk.log'"
    kill $mpv ;;
theme) # switching, the desktop's colours, and live edits of a theme file
    cp ~/.config/kdeglobals "$XDG_CONFIG_HOME/" 2>/dev/null
    export QT_QPA_PLATFORMTHEME=kde
    start --layout full
    input move:499,608 down:right up:right down:right up:right move:420,560 down:right up:right move:935,504
    tries=5 # each takes a screenshot
    color() { shot "$1"; [[ $(pixel "$1" 700 595) == "$2" ]]; } # of the space bar
    # The panel is 95% opaque on black.
    use() { "$bin/mosk" --theme "$1"; sleep 0.3; check "theme $1" color "$1" "$2"; }
    use light eeeff0; use contrast 000000; use clear 090a0b; use dark 30343a
    "$bin/mosk" --theme system; sleep 0.3; shot system
    check "the theme is remembered" grep -q '^theme=system$' "$state"
    sed -i '/^\[Colors:Button\]/,/^\[/s/^BackgroundNormal=.*/BackgroundNormal=200,0,0/' "$XDG_CONFIG_HOME/kdeglobals"
    dbus-send --session /KGlobalSettings org.kde.KGlobalSettings.notifyChange int32:0 int32:0
    check "it follows a change of the desktop's colors" color changed be0000
    "$bin/mosk" --theme nope 2>/dev/null && echo "FAIL unknown theme accepted" >>"$out/result"
    echo '{"background": "#ff0000", "key": "#00ff00", "text": "#000", "accent": "#00f"}' >"$XDG_CONFIG_HOME/mosk/themes/mine.json"
    use mine 00f200
    sed -i s/00ff00/ff00ff/ "$XDG_CONFIG_HOME/mosk/themes/mine.json"
    check "editing the file changes the keyboard" color edited f200f2
    check "no QML errors" bash -c "! grep 'qrc:' '$out/mosk.log'" ;;
tray) # the tray appears after mosk, as it can at login; start at login
    export QT_QPA_PLATFORMTHEME=kde
    start --hide
    entry=$XDG_CONFIG_HOME/autostart/mosk.desktop
    tray() { python3 "$here/faketray.py" "$@" >"$out/tray.log" 2>&1; }
    tray "Start at login"
    check "mosk finds a tray that starts later" grep -q '^registered' "$out/tray.log"
    check "it's off at first" grep -q '^entry Start at login 0' "$out/tray.log"
    check "the menu entry turns it on" grep -qF "Exec=\"$(realpath "$bin/mosk")\" --hide" "$entry"
    check "the entry is valid" desktop-file-validate "$entry"
    mkdir "$out/units"
    /usr/lib/systemd/user-generators/systemd-xdg-autostart-generator "$out/units" "$out/units" "$out/units" 2>"$out/units.log"
    check "systemd would start it at login" grep -rqF "$(realpath "$bin/mosk")" "$out/units"
    tray "Start at login"
    check "the menu shows that it's on" grep -q '^entry Start at login 1' "$out/tray.log"
    check "and turns it off" test ! -e "$entry"
    tray Click-through
    tray
    check "click-through from the tray, which shows it" grep -q '^entry Click-through 1' "$out/tray.log"
    tray Light; sleep 0.3; tray
    check "a theme from the tray" grep -q '^entry Light 1' "$out/tray.log"
    check "and the panel" grep -q '^entry Show keyboard 1' "$out/tray.log" ;;
typing) # a text key made in the editor types it on the running keyboard
    cp ~/.config/kdeglobals "$XDG_CONFIG_HOME/" 2>/dev/null
    start --layout arrows
    start_editor arrows
    input move:180,188 down up                 # select →
    input move:1148,238 down up sleep:400      # When clicked: open the list
    input key:108 key:28 sleep:300; shot kind  # Down, Enter: Type text
    input move:1100,268 down up
    for code in 46 24 32 18 57 52; do input key:$code; done # code .
    input move:1030,303 down up; sleep 0.3; shot text # Then press Enter
    input keydown:29 key:31 keyup:29
    file=$XDG_CONFIG_HOME/mosk/layouts/arrows.json
    check "the editor saves the text and Enter" grep -q '"action": {"text": "code .", "key": "KEY_ENTER"}' "$file"
    kill $edit; sleep 0.8; shot panel
    input move:1208,608 down up
    typed="" && for k in C O D E SPACE DOT ENTER; do typed+="KEY_$k down KEY_$k up "; done
    check "clicking the key types it" keys "${typed% }"
    echo '{"keys": [{"w": 3, "h": 2, "action": {"text": "5 €"}}]}' >"$XDG_CONFIG_HOME/mosk/layouts/euro.json"
    "$bin/mosk" --layout euro; sleep 0.5; input down up
    check "it says which character can't be typed" grep -qF 'Cannot send keys: Your system keyboard (English US) has no key for "€".' "$out/mosk.log"
    check "no QML errors" bash -c "! grep 'qrc:' '$out/edit.log' '$out/mosk.log'" ;;
esac
kill $mosk 2>/dev/null
grep -vE '^key' "$out/mosk.log" | sed 's/^/log  /' >>"$out/result"
