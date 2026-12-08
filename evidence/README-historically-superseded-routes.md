# Superseded routes kept as history

The files here document approaches that were **abandoned**, not shipped. They are kept because
they record measurements that cost time, and deleting a negative result is how the same mistake
gets made twice. Everything in this folder describes routes the project does NOT take.

## Wine

`wine-onpc-working-2026-12-06.md` and the `wine-onpc-*.png` screenshots record a working
Wine 11.23 prefix that ran the real grandMA2 onPC binary on Arch Linux: window mapped, real UI
rendered, show loaded. It genuinely worked as a launcher.

**Why it was rejected:** the product is meant to be a *standalone* adaptation. Running the vendor
binary through Wine is not an adaptation -- it is the Windows program with extra steps, it depends
on the vendor's redistribution terms, and it breaks whenever Wine does. The route decision is in
`port-route-decision.md`.

## AppImage of the Windows build

`appimage-*.md` record packaging the Wine route into an AppImage. Rejected for the same reason as
Wine: it packages the vendor binary rather than replacing it.

## What the shipped program actually is

The native port in `src/` and `port/`: own X11 window, own software renderer, its own show-file
reader and writer, Art-Net/sACN output. No Wine, no Windows, no vendor binaries, no Qt/GTK/SDL.
`README.md` at the repository root states this and lists what is not implemented.
