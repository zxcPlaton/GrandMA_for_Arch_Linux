#include "gma2port/fixture_catalog.hpp"
#include "gma2port/command.hpp"
#include <cassert>
#include <iostream>

using namespace gma2port;
int main() {
    FixtureProfile imported;
    imported.name = "XML:TEST|MODEL|MODE";
    imported.manufacturer = "Synthetic Test";
    imported.display_name = "Model One";
    imported.mode = "Demo";
    imported.imported = true;
    imported.slots = {{"dim", 0}, {"red", 5}};
    const auto command = fixture_catalog_patch_command(3, 2, 1, imported);
    const auto parsed = parse_command(command);
    assert(parsed.kind == CommandKind::Patch);
    assert(parsed.patch_type == imported.name && parsed.patch_footprint == 6);
    assert(parsed.patch_universe == 2 && parsed.patch_address == 1);
    assert(fixture_catalog_label(imported).find("Synthetic Test / Model One / Demo") != std::string::npos);
    PatchTable patch;
    assert(patch.set(PatchEntry{1, 2, 1, 5}));
    assert(fixture_catalog_first_address(patch, 2, 6) == 6);
    assert(fixture_catalog_first_address(patch, 1, 6) == 1);
    assert(fixture_catalog_first_address(patch, 2, 513) == 0);
    const auto layout = fixture_catalog_layout({1, 100, 740, 200});
    assert(layout.visible > 0);
    assert(fixture_catalog_row_at(layout, layout.rows_x, layout.rows_y) == 0);
    assert(fixture_catalog_row_at(layout, layout.rows_x, layout.rows_y - 1) == -1);
    assert(fixture_catalog_scroll(0, 100, 24, 5) == 19);
    assert(!fixture_catalog_profiles("DIMMER").empty());
    const auto readonly = fixture_catalog_entries("native", {"Native model"});
    assert(readonly.size() == 1 && readonly[0].profile == nullptr);
    assert(readonly[0].label.find("read only") != std::string::npos);
    std::cout << "ok: fixture catalog canonical command, known footprint, address and row geometry\n";
}
