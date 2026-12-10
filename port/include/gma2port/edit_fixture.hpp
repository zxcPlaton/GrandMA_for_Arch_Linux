#pragma once
// §B2: the Edit Fixture pop-up.
//
// §B2 names three ways to reach it (hold the name, Edit + click, `Edit Fixture N`) and describes its
// shape: a TOP table of the fixture's modules and their properties, a BOTTOM table of that module's
// attributes, and Previous / Next / close in the header. Editable fields must LOOK different from
// read-only ones -- a value you cannot change that looks like one you can is the defect.
//
// The model lives here rather than in the renderer so the drawn tables and any hit test read one
// source. It is built from REAL data only: the patch table for modules, the programmer for values.
// A fixture whose modules are not decoded yields an EMPTY top table and says so, because a made-up
// row would be the invented data the spec forbids.
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace gma2port {

struct SessionState;

constexpr std::size_t kEditFixtureHeaderCount = 3;

// Header buttons in the order the spec lists them: Previous, Next, close.
const char* edit_fixture_header_label(std::size_t index);

struct EditFixtureHeaderRect {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
};

// Height of the title band plus the button row; the tables start here, measured in window-local
// pixels from the pop-up's own origin.
constexpr int kEditFixtureBodyTop = 44;

// Geometry of one header button. A button that does not fit yields an EMPTY rect, so neither the
// renderer nor the hit test can place one outside the dialog.
EditFixtureHeaderRect edit_fixture_header_rect(int popup_x, int popup_y, int popup_w,
                                               std::size_t index);

// Which header button is under (mx, my), or -1. Same geometry the renderer draws with.
int edit_fixture_header_at(int popup_x, int popup_y, int popup_w, int mx, int my);

// One editable or read-only field.
struct EditFixtureField {
    std::string value;
    bool editable = false;
};

struct EditFixtureModel {
    // label -> field, in the console's own order. Serial numbers ARE the real data here (the patch
    // address and footprint), not a placeholder.
    std::vector<std::pair<std::string, EditFixtureField>> modules;
    // label -> field, from the programmer's own attribute values for this fixture.
    std::vector<std::pair<std::string, EditFixtureField>> attributes;
};

// Builds the pop-up's two tables for `fixture`. Returns empty tables when the port has no decoded
// data for it -- the caller then says so instead of drawing invented rows.
EditFixtureModel edit_fixture_model(const SessionState& session, int fixture);

} // namespace gma2port
