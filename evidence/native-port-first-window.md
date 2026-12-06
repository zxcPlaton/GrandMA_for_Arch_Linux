# Native port — first real window (2026-12-06)

Independent program. Not Wine. Not the vendor binary. Own window, own renderer.

## What was built
``` 
port/include/gma2port/theme.hpp    colours measured from a real onPC capture
port/include/gma2port/surface.hpp  software pixel buffer + built-in 5x7 font
port/include/gma2port/ui.hpp       console layout: title, pools, viewport, cmd, status
port/src/ui.cpp                    drawing
port/src/main.cpp                  Xlib window, XImage blit, resize, quit
```

Dependencies of the binary: **libX11, libz, libc, libstdc++**. No Qt, no GTK, no SDL,
no Wine, no GPU, no font files (glyphs are compiled in).

## Verified, not claimed

Window created and captured:
```
xwininfo: 0x600001 "grandMA2 onPC (native port)": () 1280x800+38+59
xwd size: 4099200 bytes -> evidence/port-ui-first-window.png
```

Pixel audit of the capture:
| Measurement | Result |
|---|---|
| viewport (black) | 53.1% |
| panels (40,40,40) | 39.7% |
| background (26,26,26) | 2.9% |
| accent (232,169,1) | 1787 px |
| title text pixels | 184 |
| pool text pixels | 342 |
| status text pixels | 489 |
| CMD label pixels | 49 |

So the window is not blank: panels, accent, and text all render.

## Real show data in the window
`gma2-port --check` on `rpu demo show.show.gz`:
```
version: 1.2.0.0
show:    rpu demo show
objects: 29
text:    2650
stations: 9
classes: 29
```
The show name, station names and class list come from the actual show file via
the native reader; the UI displays them.

## Build
```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target gma2-port
```
0 warnings under `-Wall -Wextra -Wpedantic -Wconversion`.

## Honest scope of this stage
This is the **shell**: it opens, lays out like the console, shows real show data,
redraws on resize, exits on Esc/q.

NOT implemented yet: cue stack editing, programmer, presets pools with real
fixture data, effect engine, Store, MA-Net, DMX output, show saving. The port
currently reads shows and presents them; it does not yet run a show.
