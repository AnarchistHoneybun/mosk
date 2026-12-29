# To test

- [ ] Unplug the HDMI monitor while mosk is showing: it should move to the laptop screen, at a place that fits, and still take clicks. Plug it back in: it should follow the primary screen. (`Panel::followScreen` in `src/panel.cpp`; never tested.)

# To build

- [ ] Secure password entry through mosk. How is undecided. Text keys aren't suitable: their text is saved as plain text in the layout file.
- [ ] Low priority: proper window cycling. With Alt locked, Tab only switches between the last two windows, because Alt is released after each Tab. Perhaps a dedicated key that keeps Alt down until a pause.
- [ ] Last: packaging (PKGBUILD or another way), once it's decided how to distribute mosk.
