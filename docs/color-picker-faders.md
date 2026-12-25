# Color Picker: primary HSB and Fader

The [grandMA2 3.9 quick-start chapter 11](https://help.malighting.com/grandMA2/en/help/grandma2_quick_start_guide/key_11_control_fixtures.html)
documents the Special Dialog, right-side mode selectors, the HSB area and
Fader mixing in HSB, RGB and CMY. The native implementation follows those
operator paths without copying MA image assets. The faders use normalized
primary-color RGB/CMY calculations, not a measured optical calibration.

Color tab → Special Dialog → Fader: choose HSB, RGB or CMY at the top
of the three faders, click a track or drag its handle. The three
representations share one color model; changing representation alone does
not edit the programmer. Hue is shown in degrees and the other faders
as percent. Dragging updates live programmer values and the preview.
HSB returns to the hue/saturation palette. Escape or X exits.

The existing conservative mapping accepts declared continuous additive
RGB or subtractive CMY fixture properties; negative physical slopes on
ColorRGB1..3 identify subtractive mixing. Primary mode does not modify
dimmer or unrelated controls. Extra declared supported additive emitters
are neutralized in primary mode. When every fixture has uniform staged
RGB/CMY values, opening the picker starts from those values; otherwise
the displayed initial white is explicitly a mixed/unstaged starting
point until editing writes the common target color.

Swatch Book and Raw Faders are displayed as unavailable rather than
inventing catalogs or an emitter mapping. No calibrated optics, Q
mixing, color-wheel correction, multi-touch or complete reference chrome
is claimed. Normal/Fine/Ultra in the programmer encoder value layer have
distinct native increments 5%, 1%, 0.1%; exact original step sizes are
not claimed.

`tests/color_picker_tests.cpp` checks conversion, boundaries and declared
mapping. `tests/live_color_faders_acceptance.py` opens the actual Special
Dialog with selected synthetic RGBW and imported CMY fixtures, uses mouse
clicks and a drag in all three Fader spaces, changes back to HSB mode,
stores cues using the ordinary desk, and verifies decoded independent
show values are complementary in the subtractive fixture. The test
also checks the RGBW white channel was neutralized. No vendor fixture
profiles, original images or real hardware output are used.
