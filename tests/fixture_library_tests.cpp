#include "gma2port/fixture_library.hpp"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string_view>
#include <cstdlib>
#include <unistd.h>

namespace fs = std::filesystem;
using gma2port::FixtureLibraryScan;
using gma2port::scan_fixture_library;

namespace {
struct TempDir {
    fs::path dir;
    TempDir() {
        std::string pattern = (fs::temp_directory_path() / "gma2-fixture-scan-XXXXXX").string();
        char* result = ::mkdtemp(pattern.data());
        assert(result);
        dir = result;
    }
    ~TempDir() { std::error_code ec; fs::remove_all(dir, ec); }
    void file(const fs::path& name, std::string_view contents) const {
        fs::create_directories((dir / name).parent_path());
        std::ofstream out(dir / name, std::ios::binary);
        out.write(contents.data(), static_cast<std::streamsize>(contents.size()));
        assert(out.good());
    }
};
std::string xml(std::string_view channels, std::string_view type_name = "Example", std::string_view mode = "2",
                std::string_view instance = "<Instance index='0' module_index='0'/>",
                std::string_view extras = {}, std::string_view ns = {}) {
    return "<?xml version='1.0' encoding='UTF-8'?><MA " + std::string(ns) + "><FixtureType name='" +
        std::string(type_name) + "' mode='" + std::string(mode) + "'><manufacturer>Lab &amp; Co</manufacturer>"
        "<Modules><Module index='0'>" + std::string(channels) + "</Module>" + std::string(extras) +
        "</Modules><Instances>" + std::string(instance) + "</Instances></FixtureType></MA>";
}
bool says(const FixtureLibraryScan& scan, std::string_view needle) {
    for (const auto& diagnostic : scan.diagnostics) if (diagnostic.find(needle) != std::string::npos) return true;
    return false;
}
constexpr std::string_view dim = "<ChannelType attribute='DIM' coarse='1'/>";
void refuse(std::string_view content, std::string_view diagnostic) {
    TempDir t;
    t.file("problem.xml", content);
    auto s = scan_fixture_library(t.dir);
    assert(s.ok && s.profiles.empty()); // an individual invalid XML is not a fatal scan
    if (!says(s, diagnostic)) {
        for (const auto& text : s.diagnostics) std::cerr << text << '\n';
        assert(false && "expected diagnostic");
    }
}
}

int main() {
    {
        TempDir t;
        t.file("nested/mover.XML", xml("<ChannelType attribute='PAN' coarse='7' fine='2'>"
            "<ChannelFunction index='0' from='-270' to='270' physfrom='-1.5' physto='1.5' min_dmx_24='0' max_dmx_24='16777215' subattribute='PAN'><ChannelSet index='0' name='Home' from_dmx='32768' to_dmx='32768.000000'/></ChannelFunction></ChannelType>"
            "<ChannelType attribute='DIM' coarse='1'/><ChannelType attribute='CUSTOM1' coarse='4'/>",
            "Example 8ch", "2", "<Instance index='0' module_index='0'/>", {},
            "xmlns='http://schemas.malighting.de/grandma2/xml/MA'"));
        t.file("guide.html", "<html>not XML</html>");
        t.file("packed.xmlp", "no packed format assumed");
        t.file("instance.xml", "\xef\xbb\xbf<?xml version='1.0'?><MA><Fixture><FixtureType name='Reference'/></Fixture></MA>");
        auto s = scan_fixture_library(t.dir);
        assert(s.ok && s.profiles.size() == 1);
        auto& p = s.profiles.front();
        assert(p.imported && !p.virtual_dimmer);
        assert(p.manufacturer == "Lab & Co" && p.display_name == "Example 8ch" && p.mode == "2");
        assert(p.source == "nested/mover.XML" && p.name == "XML:LAB%20%26%20CO|EXAMPLE%208CH|2");
        assert(p.footprint() == 7 && p.slots.size() == 3);
        assert(p.slots[0].name == "dim" && p.slots[0].offset == 0);
        assert(p.slots[1].name == "custom1" && p.slots[1].offset == 3);
        assert(p.slots[2].name == "pan" && p.slots[2].offset == 6 && p.slots[2].fine_offset == 1 && p.slots[2].is_16bit);
        const auto& f = p.slots[2].semantics.functions.at(0);
        assert(f.has_dmx && f.max_dmx_24 == 16777215 && f.has_natural && f.natural_from == -270 &&
               f.has_physical && f.physical_to == 1.5 && f.subattribute == "PAN");
        assert(fixture_channel_set_label(p.slots[2].semantics, 32768) == "Home");
        assert(fixture_channel_set_label(p.slots[2].semantics, 32769).empty());
        assert(says(s, "channel-count label says 8, explicit DMX offsets occupy 7"));
        assert(says(s, "HTML report") && says(s, "Fixture instance export"));
        assert(says(s, "packed MA2 Fixture Type XMLP format not supported"));
        assert(s.instances.size() == 1 && !s.instances[0].result.ok);
        auto again = scan_fixture_library(t.dir);
        assert(again.profiles[0].name == p.name && again.diagnostics == s.diagnostics);
    }
    {
        TempDir t;
        t.file("safe.xml", xml(dim));
        t.file("duplicate.xml", xml(dim, "eXample", "2"));
        t.file("another.xml", xml(dim, "Example", "3"));
        auto s = scan_fixture_library(t.dir);
        assert(s.ok && s.profiles.size() == 1 && s.profiles[0].mode == "3");
        assert(says(s, "duplicate.xml: duplicate fixture type identity"));
        assert(says(s, "safe.xml: duplicate fixture type identity"));
        assert(!says(s, "channel-count label")); // numeric mode is not footprint
    }
    refuse(xml("<ChannelType attribute='PAN' coarse='1' break='2'/>"), "explicit DMX break");
    refuse(xml("<ChannelType attribute='PAN' coarse='1' invert='true'/>"), "unsupported active ChannelType transform");
    refuse(xml("<ChannelType attribute='PAN' coarse='1' snap='true'/>"), "unsupported active ChannelType transform");
    refuse(xml("<ChannelType attribute='PAN' coarse='1' react_to_master='true'/>"), "unsupported active non-dimmer master transform");
    {
        TempDir t;
        t.file("neutral.xml", xml(dim, "Neutral", "1", "<Instance index='0' module_index='0' patch='1' X='1.25'/>"));
        auto s = scan_fixture_library(t.dir);
        assert(s.ok && s.profiles.size() == 1 && s.profiles.front().slots.front().offset == 0);
        assert(says(s, "Instance geometry"));
    }
    refuse(xml("<ChannelType attribute='PAN' coarse='1'><ChannelFunction index='0' min_dmx_24='123' max_dmx_24='1'/></ChannelType>"), "24-bit range");
    refuse(xml("<ChannelType attribute='PAN' coarse='1'><ChannelFunction index='0' from='nan' to='360'/></ChannelType>"), "natural/physical range");
    refuse(xml("<ChannelType attribute='PAN' coarse='1'><ChannelFunction index='0'><ChannelSet index='0' name='Oversize' from_dmx='256' to_dmx='256'/></ChannelFunction></ChannelType>"), "ChannelSet");
    {
        TempDir t;
        t.file("defaults.xml", xml("<ChannelType attribute='DIM' coarse='1' default='0'/>"
            "<ChannelType attribute='COLORRGB1' coarse='2' default='255.000000'/>"
            "<ChannelType attribute='COLORRGB2' coarse='3'/>"
            "<ChannelType attribute='PAN' coarse='4' fine='6' default='32767.5'/>"
            "<ChannelType attribute='TILT' coarse='5' default=''/>"));
        const auto scan = scan_fixture_library(t.dir);
        assert(scan.ok && scan.profiles.size() == 1);
        const auto& slots = scan.profiles.front().slots;
        assert(slots[0].default_dmx == 0 && slots[1].default_dmx == 255);
        assert(!slots[2].default_dmx && slots[3].default_dmx == 32768 && !slots[4].default_dmx);
    }
    refuse(xml("<ChannelType attribute='DIM' coarse='1' default='-1'/>"), "ChannelType default");
    refuse(xml("<ChannelType attribute='DIM' coarse='1' default='255.1'/>"), "ChannelType default");
    refuse(xml("<ChannelType attribute='PAN' coarse='1' fine='2' default='65536'/>"), "ChannelType default");
    refuse(xml("<ChannelType attribute='DIM' coarse='1' default='nan'/>"), "ChannelType default");
    {
        TempDir t;
        const std::string colors = "<ChannelType attribute='COLORRGB1' coarse='1' default='255'/>"
            "<ChannelType attribute='COLORRGB2' coarse='2' default='255'/>"
            "<ChannelType attribute='COLORRGB3' coarse='3' default='255'/>";
        t.file("virtual.xml", xml("<ChannelType attribute='DIM' feature='DIMMER' preset='DIMMER' default=''>"
            "<ChannelFunction index='0' attribute='DIM' subattribute='DIM' from='0' to='100' "
            "min_dmx_24='0' max_dmx_24='16777215' physfrom='0' physto='1'>"
            "<ChannelSet index='0' name='Closed' from_dmx='0' to_dmx='0'/>"
            "<ChannelSet index='1' name='Open' from_dmx='255' to_dmx='255'/>"
            "</ChannelFunction></ChannelType>" + colors));
        const auto scan = scan_fixture_library(t.dir);
        assert(scan.ok && scan.profiles.size() == 1);
        const auto& p = scan.profiles.front();
        assert(p.virtual_dimmer && !p.virtual_dimmer_default && p.footprint() == 3);
        assert(p.has("dim") && p.offset_of("dim") == -1 && p.default_percent("dim") == 0);
        assert(p.virtual_dimmer_semantics.functions.front().sets.back().name == "Open");
        refuse(xml("<ChannelType attribute='DIM'/>"), "explicit ChannelType positions");
        refuse(xml("<ChannelType attribute='DIM'/>" + colors + "<ChannelType attribute='PAN' coarse='4'/>"), "unsupported non-additive");
        refuse(xml("<ChannelType attribute='DIM' default='256'/>" + colors), "virtual DIM default");
        refuse(xml("<ChannelType attribute='DIM' fine='4'/>" + colors), "coarse offset");
        refuse(xml("<ChannelType attribute='DIM' ultra='4'/>" + colors), "coarse offset");
        refuse(xml("<ChannelType attribute='DIM'/>" + colors + "<ChannelType attribute='DIMMER' coarse='4'/>"), "no physical DIM");
        TempDir no_virtual;
        refuse(xml(colors), "nonzero ColorRGB default requires");
        no_virtual.file("rgb.xml",xml("<ChannelType attribute='COLORRGB1' coarse='1' default='0'/>"));
        const auto physical = scan_fixture_library(no_virtual.dir);
        assert(physical.profiles.size()==1 && !physical.profiles.front().virtual_dimmer);
    }
    refuse(xml("<ChannelType attribute='PAN' coarse='0'/>"), "coarse offset");
    refuse(xml("<ChannelType attribute='PAN' coarse='513'/>"), "coarse offset");
    refuse(xml("<ChannelType attribute='PAN' coarse='2.5'/>"), "coarse offset");
    refuse(xml("<ChannelType attribute='PAN' coarse='99999999999999999999999'/>"), "coarse offset");
    refuse(xml("<ChannelType attribute='PAN' coarse='1' fine='0'/>"), "fine offset");
    refuse(xml("<ChannelType attribute='PAN' coarse='1' fine='1'/>"), "duplicate physical DMX position");
    refuse(xml("<ChannelType attribute='PAN' coarse='1' fine='3'/><ChannelType attribute='DIM' coarse='3'/>"), "duplicate physical DMX position");
    refuse(xml("<ChannelType attribute='PAN' coarse='1'/><ChannelType attribute='pan' coarse='2'/>"), "duplicate channel attribute");
    refuse(xml("<ChannelType coarse='1'/>"), "attribute name");
    {
        TempDir t;
        t.file("ultra.xml", xml("<ChannelType attribute='PAN' coarse='5' fine='2' ultra='8' default='16777215'>"
            "<ChannelFunction index='0' min_dmx_24='0' max_dmx_24='16777215'>"
            "<ChannelSet index='0' name='Maximum' from_dmx='16777215' to_dmx='16777215'/>"
            "</ChannelFunction></ChannelType>"));
        const auto scan = scan_fixture_library(t.dir);
        assert(scan.ok && scan.profiles.size() == 1);
        const auto& p = scan.profiles.front();
        const auto& slot = p.slots.front();
        assert(p.footprint() == 8 && slot.offset == 4 && slot.fine_offset == 1 && slot.ultra_offset == 7);
        assert(slot.native_max() == 16777215 && slot.default_dmx == 16777215);
        assert(slot.semantics.functions.at(0).sets.at(0).to_dmx == 16777215);
    }
    refuse(xml("<ChannelType attribute='PAN' coarse='1' ultra='3'/>"), "ultra offset requires");
    refuse(xml("<ChannelType attribute='PAN' coarse='1' fine='2' ultra='513'/>"), "ultra offset requires");
    refuse(xml("<ChannelType attribute='PAN' coarse='1' fine='2' ultra='2'/>"), "duplicate physical DMX position");
    refuse(xml("<ChannelType attribute='PAN' coarse='1' fine='2' ultra='3'/><ChannelType attribute='DIM' coarse='3'/>"), "duplicate physical DMX position");
    refuse(xml("<ChannelType attribute='PAN' coarse='1' fine='2' ultra='3' default='16777216'/>"), "ChannelType default");
    refuse(xml(dim, "Example", "2", "<Instance index='0' module_index='1'/>"), "references a different Module");
    refuse(xml(dim, "Example", "2", "<Instance index='0' module_index='0' patch='2'/>"), "unsupported Instance field");
    refuse(xml(dim, "Example", "2", "<Instance index='0' module_index='0'><Patch/></Instance>"), "unsupported nested Instance data");
    refuse(xml(dim, "Example", "2", "<Instance index='0' module_index='0'/><Instance index='1' module_index='0'/>"), "multiple instances");
    refuse(xml(dim, "Example", "2", "<Instance index='0' module_index='0'/>", "<Module index='1'/>"), "multiple modules");
    refuse("<MA><FixtureType/><FixtureType/></MA>", "missing or invalid FixtureType metadata");
    refuse("<html><MA/></html>", "not an MA2 XML document");
    refuse("<MA xmlns='urn:not-ma2'/>", "not an MA2 XML document");
    refuse("<MA><FixtureType name='X'>", "invalid XML");
    refuse("<!DOCTYPE MA SYSTEM 'file:///etc/passwd'><MA/>", "DTD/entity declarations are forbidden");
    refuse("<!DOCTYPE MA [<!ENTITY x SYSTEM 'https://invalid.invalid/entity'>]><MA>&x;</MA>", "DTD/entity declarations are forbidden");
    refuse("<!DOCTYPE MA [<!ENTITY a 'repeat'><!ENTITY b '&a;&a;&a;'>]><MA>&b;</MA>", "DTD/entity declarations are forbidden");
    refuse(std::string(2 * 1024 * 1024 + 1, 'x'), "size limit");
    {
        std::string deep = "<MA>";
        for (int i = 0; i < 40; ++i) deep += "<wrapper>";
        for (int i = 0; i < 40; ++i) deep += "</wrapper>";
        deep += "</MA>";
        refuse(deep, "depth exceeds");
    }
    {
        TempDir outside, library;
        outside.file("external.xml", xml(dim));
        fs::create_symlink(outside.dir / "external.xml", library.dir / "symlink.xml");
        fs::create_directory_symlink(outside.dir, library.dir / "outside-dir");
        auto s = scan_fixture_library(library.dir);
        assert(s.ok && s.profiles.empty() && says(s, "symlinks are not followed"));
        const auto symlink_root = scan_fixture_library(library.dir / "outside-dir");
        assert(!symlink_root.ok && symlink_root.profiles.empty());
        const auto absent = scan_fixture_library(library.dir / "absent");
        assert(!absent.ok && absent.profiles.empty());
        library.file("a/b/c/d/e/f/g/h/i/deep.xml", xml(dim));
        s = scan_fixture_library(library.dir);
        assert(!s.ok && s.profiles.empty() && says(s, "directory levels"));
    }
    std::cout << "all fixture library tests passed\n";
}
