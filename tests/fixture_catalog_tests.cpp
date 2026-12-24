#include "gma2port/fixture_catalog.hpp"
#include "gma2port/command.hpp"
#include "gma2port/console.hpp"
#include "gma2port/programmer.hpp"
#include "gma2port/fixture_library_startup.hpp"
#include <cassert>
#include <iostream>
#include <filesystem>
#include <fstream>
#include <cstdlib>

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
    imported.slots[1].is_16bit = true;
    imported.slots[1].fine_offset = 2;
    auto& semantics = imported.slots[1].semantics;
    imported.slots[1].default_dmx = 32768;
    semantics.feature = "Color";
    semantics.preset = "Color preset";
    FixtureChannelFunction function;
    function.index = 3;
    function.name = "Synthetic function";
    function.attribute = "RED";
    function.subattribute = "Red level";
    function.feature = "Function feature";
    function.preset = "Function preset";
    function.has_dmx = true;
    function.min_dmx_24 = 123;
    function.max_dmx_24 = 16777215;
    function.has_natural = true;
    function.natural_from = -1.5;
    function.natural_to = 0.125;
    function.has_physical = true;
    function.physical_from = 5;
    function.physical_to = 0;
    function.sets = {{7, "Open", 10, 65535}};
    semantics.functions.push_back(function);
    FixtureChannelFunction undeclared;
    undeclared.index = 4;
    semantics.functions.push_back(undeclared);
    auto details = fixture_catalog_detail_rows(imported);
    const auto has = [&](const std::string& row) {
        return std::find(details.begin(), details.end(), row) != details.end();
    };
    assert(has("Slot: dim | coarse offset 0 | no fine"));
    assert(has("Slot: red | coarse offset 5 | fine offset 2"));
    assert(has("  Feature: Color") && has("  Preset: Color preset"));
    assert(has("  Default raw DMX: 32768"));
    imported.slots[1].ultra_offset = 7;
    auto wide_detail = fixture_catalog_detail_rows(imported);
    assert(std::find(wide_detail.begin(), wide_detail.end(), "Slot: red | coarse offset 5 | fine offset 2 | ultra offset 7") != wide_detail.end());
    assert(has("  Function #3: Synthetic function") && has("  Function #4"));
    assert(has("    DMX24: 123 .. 16777215"));
    assert(has("    Natural: -1.5 .. 0.125"));
    assert(has("    Physical: 5 .. 0"));
    assert(has("    Set #7 | DMX raw 10 .. 65535 | Open"));
    assert(!has("    DMX24: 0 .. 0") && !has("    Natural: 0 .. 0"));
    imported.slots[1] = {"red", 5}; // remaining tests use the original profile
    PatchTable patch;
    assert(patch.set(PatchEntry{1, 2, 1, 5}));
    assert(fixture_catalog_first_address(patch, 2, 6) == 6);
    assert(fixture_catalog_first_address(patch, 1, 6) == 1);
    assert(fixture_catalog_first_address(patch, 2, 513) == 0);
    // Existing imported type reserves eleven physical channels although only
    // ten are decoded. Re-selecting the same case-insensitive ID must not free
    // the eleventh address or route through a type replacement with active data.
    FixtureProfile reserved = imported;
    reserved.name = "XML:TEST|RESERVED|MODE";
    reserved.slots = {{"dim", 0}, {"red", 9}};
    assert(register_fixture_profiles({reserved}).ok);
    Console console;
    Programmer programmer;
    auto run = [&](const std::string& line) {
        const auto cmd = parse_command(line);
        assert(cmd.kind != CommandKind::Invalid);
        static_cast<void>(programmer.apply(cmd, &console.patch()));
        return console.apply(cmd, programmer).ok;
    };
    assert(run("Patch Fixture 70 At Universe 1 Address 502 Footprint 11 Type \"" + reserved.name + "\""));
    console.patch().set_type(70, fixture_catalog_fold(reserved.name));
    assert(run("Fixture 70 At Red 50"));
    auto plan = fixture_catalog_patch_plan(console.patch(), 70, 2, reserved);
    assert(plan.same_type && plan.universe == 1 && plan.address == 502 && plan.footprint == 11);
    auto reselect = fixture_catalog_patch_command(70, plan.universe, plan.address,
                                                  reserved, plan.footprint, plan.same_type);
    const auto edit = parse_command(reselect);
    assert(edit.kind == CommandKind::Patch && edit.patch_has_footprint && edit.patch_footprint == 11);
    assert(edit.patch_type.empty()); // no spurious case-sensitive type replacement
    assert(run(reselect));
    assert(console.patch().find(70)->footprint == 11);
    assert(console.patch().type_of(70) == fixture_catalog_fold(reserved.name));
    assert(programmer.attributes().at({70,"red"}) == 50);
    assert(!console.patch().set(PatchEntry{71, 1, 512, 1})); // reservation still blocks neighbor
    assert(fixture_catalog_first_address(console.patch(), 1, 11) == 1);

    // Genuine replacement may need a different start address; suggestions
    // account for its new full span and do not overlap neighboring fixtures.
    FixtureProfile replacement = imported;
    replacement.name = "XML:TEST|REPLACEMENT|MODE";
    replacement.slots = {{"dim", 0}, {"red", 11}};
    PatchTable replacement_patch;
    assert(replacement_patch.set(PatchEntry{7, 2, 20, 11}));
    assert(replacement_patch.set(PatchEntry{8, 2, 31, 12}));
    replacement_patch.set_type(7, reserved.name);
    plan = fixture_catalog_patch_plan(replacement_patch, 7, 1, replacement);
    assert(!plan.same_type && plan.previous_address == 20 && plan.previous_footprint == 11);
    assert(plan.universe == 2 && plan.address == 1 && plan.footprint == 12);
    const auto change = parse_command(fixture_catalog_patch_command(7, plan.universe, plan.address,
                                                                    replacement, plan.footprint));
    assert(change.kind == CommandKind::Patch && change.patch_type == replacement.name);
    assert(change.patch_footprint == 12 && change.patch_address == 1);

    const auto layout = fixture_catalog_layout({1, 100, 740, 200});
    assert(layout.visible > 0);
    assert(fixture_catalog_row_at(layout, layout.rows_x, layout.rows_y) == 0);
    assert(fixture_catalog_row_at(layout, layout.rows_x, layout.rows_y - 1) == -1);
    assert(fixture_catalog_scroll(0, 100, 24, 5) == 19);
    assert(!fixture_catalog_profiles("DIMMER").empty());
    const auto readonly = fixture_catalog_entries("native", {"Native model"});
    assert(readonly.size() == 1 && readonly[0].profile == nullptr);
    assert(readonly[0].label.find("read only") != std::string::npos);
    // Startup shows actual scanned directory metadata, continues on a bad
    // individual XML, refuses a fatal directory, and never replaces an ID.
    namespace fs = std::filesystem;
    struct TempDir {
        fs::path path;
        TempDir() {
            std::string pattern = (fs::temp_directory_path() / "catalog-startup-XXXXXX").string();
            const auto* made = ::mkdtemp(pattern.data());
            assert(made);
            path = made;
        }
        ~TempDir() { std::error_code ec; fs::remove_all(path, ec); }
    } temp;
    const auto make_xml = [&](const fs::path& dir, const char* filename, int coarse) {
        fs::create_directories(dir);
        std::ofstream out(dir / filename);
        out << "<MA><FixtureType name='Retain Startup' mode='1'><manufacturer>Lab</manufacturer>"
            << "<Modules><Module index='0'><ChannelType attribute='DIM' coarse='" << coarse
            << "'/></Module></Modules><Instances><Instance index='0' module_index='0'/>"
            << "</Instances></FixtureType></MA>";
        assert(out.good());
    };
    const auto original = temp.path / "original";
    const auto conflict = temp.path / "conflict";
    const auto duplicate = temp.path / "duplicate";
    make_xml(original, "first.xml", 1);
    std::ofstream(original / "bad.xml") << "<MA><FixtureType";
    auto report = load_fixture_library_at_startup("unused", original);
    assert(report.explicit_directory_ok && report.added == 1 && !report.diagnostics.empty());
    assert(report.sources.size() == 1 && report.sources[0].find(original.string()) != std::string::npos);
    const std::string id = "XML:LAB|RETAIN%20STARTUP|1";
    assert(find_profile(id) && find_profile(id)->source == "first.xml");
    make_xml(conflict, "conflict.xml", 2);
    report = load_fixture_library_at_startup("unused", conflict);
    assert(report.explicit_directory_ok && report.added == 0);
    assert(std::any_of(report.diagnostics.begin(), report.diagnostics.end(),
                       [](const std::string& d){ return d.find("Conflicting fixture profile ID") != std::string::npos; }));
    make_xml(duplicate, "duplicate.xml", 1);
    report = load_fixture_library_at_startup("unused", duplicate);
    assert(report.explicit_directory_ok && report.added == 0);
    assert(std::any_of(report.diagnostics.begin(), report.diagnostics.end(),
                       [](const std::string& d){ return d.find("metadata unchanged") != std::string::npos; }));
    assert(find_profile(id)->source == "first.xml" && find_profile(id)->footprint() == 1);
    const auto link = temp.path / "linked";
    fs::create_directory_symlink(original, link);
    report = load_fixture_library_at_startup("unused", link);
    assert(!report.explicit_directory_ok && report.added == 0);
    assert(std::any_of(report.diagnostics.begin(), report.diagnostics.end(),
                       [](const std::string& d){ return d.find("scan failed") != std::string::npos; }));
    std::cout << "ok: fixture catalog canonical command, known footprint, address and row geometry\n";
}
