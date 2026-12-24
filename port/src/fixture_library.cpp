#include "gma2port/fixture_library.hpp"

#include <expat.h>
#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cmath>
#include <filesystem>
#include <map>
#include <memory>
#include <set>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <vector>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace gma2port {
namespace {
namespace fs = std::filesystem;
constexpr std::size_t kMaxFile = 2 * 1024 * 1024;
constexpr std::size_t kMaxDepth = 32;
constexpr std::size_t kMaxEntries = 32768;
constexpr int kMaxDirectoryDepth = 8;
constexpr std::size_t kMaxTotalBytes = 256 * 1024 * 1024;
constexpr std::size_t kMaxTotalSlots = 262144;
constexpr std::size_t kMaxSemanticEntries = 524288;
constexpr std::size_t kMaxMetadata = 256;
constexpr int kMaxOffset = 512;
constexpr char kNsSeparator = '\x1f';
constexpr std::string_view kMaNs = "http://schemas.malighting.de/grandma2/xml/MA";

char ascii_lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }
std::string lower(std::string_view s) {
    std::string out(s);
    std::transform(out.begin(), out.end(), out.begin(), ascii_lower);
    return out;
}
std::string trim(std::string_view s) {
    auto space = [](char c) { return c == ' ' || c == '\r' || c == '\n' || c == '\t'; };
    while (!s.empty() && space(s.front())) s.remove_prefix(1);
    while (!s.empty() && space(s.back())) s.remove_suffix(1);
    return std::string(s);
}
bool metadata_ok(std::string_view s) {
    return s.size() <= kMaxMetadata && std::none_of(s.begin(), s.end(), [](unsigned char c) {
        return c < 0x20 || c == 0x7f;
    });
}
// Names are deterministic, token-safe, injectively escaped, and independent of
// the user's directory or filename. ASCII case-folding matches the existing
// profile registry; UTF-8 bytes are preserved by percent encoding.
std::string id_part(std::string_view s) {
    constexpr std::string_view hex = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : s) {
        if (c >= 'a' && c <= 'z') c = static_cast<unsigned char>(c - 'a' + 'A');
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-') {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back('%');
            out.push_back(hex[c >> 4]);
            out.push_back(hex[c & 15]);
        }
    }
    return out;
}
std::pair<std::string_view, std::string_view> split_name(std::string_view s) {
    auto sep = s.find(kNsSeparator);
    if (sep == std::string_view::npos) return {{}, s};
    return {s.substr(0, sep), s.substr(sep + 1)};
}
std::string_view attr(const XML_Char** attrs, std::string_view key) {
    for (std::size_t i = 0; attrs[i]; i += 2)
        if (attrs[i] == key) return attrs[i + 1];
    return {};
}
bool has_attr(const XML_Char** attrs, std::string_view key) {
    for (std::size_t i = 0; attrs[i]; i += 2) if (attrs[i] == key) return true;
    return false;
}
bool integer(std::string_view text, int& out, int min, int max) {
    if (text.empty()) return false;
    const auto r = std::from_chars(text.data(), text.data() + text.size(), out);
    return r.ec == std::errc{} && r.ptr == text.data() + text.size() && out >= min && out <= max;
}
bool number(std::string_view text, double& out) {
    if (text.empty()) return false;
    const auto r = std::from_chars(text.data(), text.data() + text.size(), out);
    return r.ec == std::errc{} && r.ptr == text.data() + text.size() &&
           std::isfinite(out) && std::abs(out) <= 1e15;
}
bool raw_integer(std::string_view text, int& out, int min, int max) {
    if (integer(text, out, min, max)) return true;
    double raw = 0;
    if (!number(text, raw) || raw < min || raw > max || raw != std::trunc(raw)) return false;
    out = static_cast<int>(raw);
    return true;
}
// XML fixtures express defaults in their declared DMX resolution. Integer
// and decimal exports occur; round fractional raw counts to the nearest
// physical DMX count, without locale or floating-point ambiguity.
bool raw_default(std::string_view text, unsigned max, std::uint32_t& result) {
    const auto dot = text.find('.');
    const auto whole = text.substr(0, dot);
    unsigned value = 0;
    if (whole.empty()) return false;
    const auto r = std::from_chars(whole.data(), whole.data() + whole.size(), value);
    if (r.ec != std::errc{} || r.ptr != whole.data() + whole.size() || value > max)
        return false;
    if (dot != std::string_view::npos) {
        const auto frac = text.substr(dot + 1);
        if (frac.empty() || !std::all_of(frac.begin(), frac.end(), [](char c) {
                return c >= '0' && c <= '9';
            })) return false;
        if (value == max && std::any_of(frac.begin(), frac.end(), [](char c) { return c != '0'; }))
            return false;
        if (frac.front() >= '5') ++value;
    }
    result = value;
    return result <= max;
}
bool attribute_ok(std::string_view s) {
    if (s.empty() || s.size() > 96) return false;
    return std::all_of(s.begin(), s.end(), [](unsigned char c) {
        return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
               (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.';
    }) && !(s.front() >= '0' && s.front() <= '9');
}

// RAII descriptors and bounded reads: no symlinks, FIFOs or device nodes; a
// file changed between directory enumeration and open is still checked.
struct Fd {
    int value;
    ~Fd() { if (value >= 0) ::close(value); }
    void reset(int next) { if (value >= 0) ::close(value); value = next; }
};
bool read_file(const fs::path& directory, const fs::path& relative, std::string& data, std::string& error) {
    // Open every path component relative to an already-open directory, not by
    // resolving a pathname that might have been swapped to an outside symlink.
    Fd fd{::open(directory.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_DIRECTORY)};
    for (auto component = relative.begin(); fd.value >= 0 && component != relative.end(); ++component) {
        if (*component == "." || *component == ".." || component->is_absolute()) {
            error = "invalid relative library path"; return false;
        }
        const bool last = std::next(component) == relative.end();
        fd.reset(::openat(fd.value, component->c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW |
                          (last ? O_NONBLOCK : O_DIRECTORY)));
    }
    struct stat st{};
    if (fd.value < 0 || ::fstat(fd.value, &st) != 0 || !S_ISREG(st.st_mode)) {
        error = "not a readable regular file (symlinks are not followed)";
        return false;
    }
    if (st.st_size < 0 || static_cast<std::uintmax_t>(st.st_size) > kMaxFile) {
        error = "XML exceeds 2 MiB size limit";
        return false;
    }
    std::array<char, 8192> buf{};
    for (;;) {
        const auto n = ::read(fd.value, buf.data(), buf.size());
        if (n < 0) { error = "file read failed"; return false; }
        if (!n) return true;
        const auto count = static_cast<std::size_t>(n);
        if (count > kMaxFile - data.size()) { error = "XML exceeds 2 MiB size limit"; return false; }
        data.append(buf.data(), count);
    }
}

enum class Tag { Other, Root, Type, Modules, Module, Instances, Instance, Manufacturer, Channel, Function, Set, Wheels };
struct Frame { Tag tag; std::string text; };
struct Parse {
    XML_Parser parser = nullptr;
    std::vector<Frame> stack;
    std::string root_ns;
    FixtureProfile profile;
    std::set<std::string> names;
    std::set<std::string> ignored_fields;
    std::array<bool, kMaxOffset> used{};
    std::string error;
    int types = 0, fixtures = 0, module_lists = 0, modules = 0, instance_lists = 0, instances = 0;
    int module_index = -1, instance_module = -1;
    bool manufacturer_seen = false;
    bool current_virtual = false;
    bool aborted = false;

    void fail(std::string message) {
        aborted = true;
        if (error.empty()) error = std::move(message);
        XML_StopParser(parser, XML_FALSE);
    }
    void note_fields(const XML_Char** attrs, std::string_view category,
                     std::initializer_list<std::string_view> recognized) {
        for (std::size_t i = 0; attrs[i]; i += 2) {
            const std::string_view key = attrs[i];
            if (std::find(recognized.begin(), recognized.end(), key) == recognized.end() &&
                metadata_ok(key) && ignored_fields.size() < 128)
                ignored_fields.emplace(std::string(category) + "." + std::string(key));
        }
    }
    void start(std::string_view name, const XML_Char** attrs) {
        if (stack.size() >= kMaxDepth) { fail("XML depth exceeds 32"); return; }
        const auto [ns, local] = split_name(name);
        Tag tag = Tag::Other;
        const Tag parent = stack.empty() ? Tag::Other : stack.back().tag;
        if (stack.empty()) {
            if (local != "MA" || (!ns.empty() && ns != kMaNs)) {
                fail("not an MA2 XML document (expected MA root)"); return;
            }
            root_ns = ns;
            tag = Tag::Root;
        } else if (parent == Tag::Instance) {
            fail("unsupported nested Instance data"); return;
        } else if (ns == root_ns) {
            if (parent == Tag::Root && local == "FixtureType") {
                if (++types != 1) { fail("multiple top-level FixtureType elements are not supported"); return; }
                tag = Tag::Type;
                profile.display_name = trim(attr(attrs, "name"));
                profile.mode = trim(attr(attrs, "mode"));
                profile.manufacturer = trim(attr(attrs, "manufacturer"));
                manufacturer_seen = has_attr(attrs, "manufacturer");
                if (profile.display_name.empty() || !metadata_ok(profile.display_name) ||
                    !metadata_ok(profile.mode) || !metadata_ok(profile.manufacturer)) {
                    fail("missing or invalid FixtureType metadata"); return;
                }
            } else if (parent == Tag::Root && local == "Fixture") {
                ++fixtures;
            } else if (parent == Tag::Type && local == "manufacturer") {
                if (manufacturer_seen) { fail("duplicate manufacturer metadata"); return; }
                manufacturer_seen = true; tag = Tag::Manufacturer;
            } else if (parent == Tag::Type && local == "Wheels") {
                tag = Tag::Wheels;
            } else if (parent == Tag::Wheels) {
                ignored_fields.emplace("Wheels (wheel/slot behavior not interpreted)");
            } else if (parent == Tag::Type && local == "Modules") {
                if (++module_lists != 1) { fail("duplicate Modules element"); return; }
                tag = Tag::Modules;
            } else if (parent == Tag::Modules && local == "Module") {
                if (++modules != 1) { fail("multiple modules are not supported"); return; }
                if (!integer(attr(attrs, "index"), module_index, 0, 1000000)) {
                    fail("Module index is missing or invalid"); return;
                }
                tag = Tag::Module;
            } else if (parent == Tag::Type && local == "Instances") {
                if (++instance_lists != 1) { fail("duplicate Instances element"); return; }
                tag = Tag::Instances;
            } else if (parent == Tag::Instances && local == "Instance") {
                if (++instances != 1) { fail("multiple instances are not supported"); return; }
                int index = -1;
                if (!integer(attr(attrs, "index"), index, 0, 1000000) ||
                    !integer(attr(attrs, "module_index"), instance_module, 0, 1000000)) {
                    fail("Instance index or module_index is missing or invalid"); return;
                }
                // The documented Patch column is an offset relative to the
                // fixture base. A single explicit patch=1 is the neutral start;
                // do not infer rebasing or parent links for other values.
                for (std::size_t i = 0; attrs[i]; i += 2) {
                    std::string_view key = attrs[i];
                    if (key == "index" || key == "module_index") continue;
                    if (key == "patch" && std::string_view(attrs[i+1]) == "1") continue;
                    if (key == "X" || key == "Y" || key == "Z" || key == "locked") {
                        ignored_fields.emplace("Instance geometry (not used by physical DMX mapping)");
                        continue;
                    }
                    fail("unsupported Instance field: " + std::string(key)); return;
                }
                tag = Tag::Instance;
            } else if (parent == Tag::Module && local == "ChannelType") {
                add_channel(attrs);
                if (!error.empty()) return;
                tag = Tag::Channel;
            } else if (parent == Tag::Channel && local == "ChannelFunction") {
                add_function(attrs);
                if (!error.empty()) return;
                tag = Tag::Function;
            } else if (parent == Tag::Function && local == "ChannelSet") {
                add_set(attrs);
                if (!error.empty()) return;
                tag = Tag::Set;
            } else if (parent == Tag::Manufacturer) {
                fail("manufacturer must be plain text"); return;
            } else if ((local == "Module" || local == "Instance" || local == "ChannelType" ||
                        local == "ChannelFunction" || local == "ChannelSet") && types) {
                fail("unexpected placement of " + std::string(local)); return;
            }
        } else if (parent == Tag::Root || parent == Tag::Type || parent == Tag::Modules ||
                   parent == Tag::Module || parent == Tag::Instances || parent == Tag::Instance ||
                   parent == Tag::Manufacturer || parent == Tag::Channel || parent == Tag::Function || parent == Tag::Set || parent == Tag::Wheels) {
            fail("foreign namespace in fixture structure"); return;
        }
        stack.push_back({tag, {}});
    }
    void add_channel(const XML_Char** attrs) {
        const auto raw = attr(attrs, "attribute");
        if (!attribute_ok(raw)) { fail("ChannelType has invalid or missing attribute name"); return; }
        std::string name = lower(raw);
        current_virtual = false;
        if (!names.insert(name).second) { fail("duplicate channel attribute: " + name); return; }
        // Only the documented explicit coarse/fine/ultra form is supported.
        for (std::string_view field : {"ultrafine", "ultra_fine", "virtual"}) {
            if (has_attr(attrs, field)) { fail("unsupported ChannelType field: " + std::string(field)); return; }
        }
        // The current patch has only one independently addressed DMX break.
        // A declared break field must not be silently flattened or guessed.
        for (auto field : {"break", "dmx_break", "break_index", "dmx_break_index"})
            if (has_attr(attrs, field)) { fail("explicit DMX break is unsupported"); return; }
        // Unsupported active DMX transforms cannot be represented by the raw
        // percentage backend. Refuse them instead of writing inverted/mode-
        // dependent output as if the raw mapping were equivalent.
        for (auto field : {"invert", "profile", "dmx_profile", "mode", "mode_channel", "react_to_dim", "snap", "trigger"}) {
            if (!has_attr(attrs, field)) continue;
            const auto v = lower(trim(attr(attrs, field)));
            if (!v.empty() && v != "0" && v != "false" && v != "none" && v != "off") {
                fail("unsupported active ChannelType transform: " + std::string(field)); return;
            }
        }
        if (name != "dim" && name != "dimmer") {
            for (auto field : {"react_to_master", "master"}) {
                if (!has_attr(attrs, field)) continue;
                const auto v = lower(trim(attr(attrs, field)));
                if (!v.empty() && v != "0" && v != "false" && v != "none" && v != "off") {
                    fail("unsupported active non-dimmer master transform: " + std::string(field)); return;
                }
            }
        }
        note_fields(attrs, "ChannelType", {"index", "attribute", "feature", "preset", "coarse", "fine", "ultra", "default"});
        if (!has_attr(attrs, "coarse") && name == "dim" && !has_attr(attrs, "fine") && !has_attr(attrs, "ultra")) {
            current_virtual = true;
            profile.virtual_dimmer = true;
            profile.virtual_dimmer_semantics.feature = attr(attrs,"feature");
            profile.virtual_dimmer_semantics.preset = attr(attrs,"preset");
            if (has_attr(attrs,"default") && !trim(attr(attrs,"default")).empty()) {
                std::uint32_t v = 0;
                if (!raw_default(attr(attrs,"default"),255u,v)) { fail("virtual DIM default outside logical 8-bit range"); return; }
                profile.virtual_dimmer_default = v;
            }
            return;
        }
        int coarse = 0, fine = 0, ultra = 0;
        if (!integer(attr(attrs, "coarse"), coarse, 1, kMaxOffset)) {
            fail("ChannelType coarse offset must be an integer in 1..512"); return;
        }
        const bool has_fine = has_attr(attrs, "fine");
        if (has_fine && !integer(attr(attrs, "fine"), fine, 1, kMaxOffset)) {
            fail("ChannelType fine offset must be an integer in 1..512"); return;
        }
        const bool has_ultra = has_attr(attrs, "ultra");
        if (has_ultra && (!has_fine || !integer(attr(attrs, "ultra"), ultra, 1, kMaxOffset))) {
            fail("ChannelType ultra offset requires explicit fine and integer in 1..512"); return;
        }
        auto occupy = [&](int pos) {
            auto& flag = used[static_cast<std::size_t>(pos - 1)];
            if (flag) { fail("duplicate physical DMX position " + std::to_string(pos)); return false; }
            flag = true; return true;
        };
        if (!occupy(coarse) || (has_fine && !occupy(fine)) || (has_ultra && !occupy(ultra))) return;
        AttributeSlot slot;
        slot.name = std::move(name);
        slot.offset = static_cast<std::uint16_t>(coarse - 1);
        slot.is_16bit = has_fine;
        slot.fine_offset = has_fine ? fine - 1 : -1;
        slot.ultra_offset = has_ultra ? ultra - 1 : -1;
        slot.semantics.feature = std::string(attr(attrs, "feature"));
        slot.semantics.preset = std::string(attr(attrs, "preset"));
        if (has_attr(attrs, "default") && !trim(attr(attrs, "default")).empty()) {
            std::uint32_t value = 0;
            if (!raw_default(attr(attrs, "default"), slot.native_max(), value)) {
                fail("ChannelType default must be a nonnegative DMX value within declared 8/16/24-bit resolution");
                return;
            }
            slot.default_dmx = value;
        }
        profile.slots.push_back(std::move(slot));
    }
    void add_function(const XML_Char** attrs) {
        note_fields(attrs, "ChannelFunction", {"index", "subattribute", "attribute", "name", "feature", "preset",
                    "from", "to", "physfrom", "physto", "min_dmx_24", "max_dmx_24"});
        auto& functions = current_virtual ? profile.virtual_dimmer_semantics.functions : profile.slots.back().semantics.functions;
        if (functions.size() >= kMaxFixtureChannelFunctions) { fail("too many channel functions"); return; }
        FixtureChannelFunction f;
        if (!integer(attr(attrs, "index"), f.index, 0, 1000000)) {
            fail("missing or invalid ChannelFunction index"); return;
        }
        f.subattribute = attr(attrs, "subattribute"); f.attribute = attr(attrs, "attribute");
        f.name = attr(attrs, "name"); f.feature = attr(attrs, "feature"); f.preset = attr(attrs, "preset");
        auto pair = [&](const char* a, const char* b, bool& has, double& first, double& last) {
            has = has_attr(attrs, a) || has_attr(attrs, b);
            return !has || (number(attr(attrs, a), first) && number(attr(attrs, b), last));
        };
        if (!pair("from", "to", f.has_natural, f.natural_from, f.natural_to) ||
            !pair("physfrom", "physto", f.has_physical, f.physical_from, f.physical_to)) {
            fail("invalid or incomplete ChannelFunction natural/physical range"); return;
        }
        int lo = 0, hi = 0;
        f.has_dmx = has_attr(attrs, "min_dmx_24") || has_attr(attrs, "max_dmx_24");
        if (f.has_dmx && (!raw_integer(attr(attrs, "min_dmx_24"), lo, 0, 16777215) ||
            !raw_integer(attr(attrs, "max_dmx_24"), hi, lo, 16777215))) {
            fail("invalid or incomplete ChannelFunction raw 24-bit range"); return;
        }
        f.min_dmx_24 = static_cast<std::uint32_t>(lo);
        f.max_dmx_24 = static_cast<std::uint32_t>(hi);
        functions.push_back(std::move(f));
    }
    void add_set(const XML_Char** attrs) {
        note_fields(attrs, "ChannelSet", {"index", "name", "from_dmx", "to_dmx"});
        auto& sets = (current_virtual ? profile.virtual_dimmer_semantics : profile.slots.back().semantics).functions.back().sets;
        if (sets.size() >= kMaxFixtureChannelSets) { fail("too many channel sets"); return; }
        FixtureChannelSet cs;
        int lo = 0, hi = 0;
        const int max = current_virtual ? 255 : static_cast<int>(profile.slots.back().native_max());
        if (!integer(attr(attrs, "index"), cs.index, 0, 1000000) ||
            !raw_integer(attr(attrs, "from_dmx"), lo, 0, max) ||
            !raw_integer(attr(attrs, "to_dmx"), hi, lo, max)) {
            fail("missing or invalid ChannelSet index/native DMX range"); return;
        }
        cs.name = attr(attrs, "name");
        cs.from_dmx = static_cast<std::uint32_t>(lo); cs.to_dmx = static_cast<std::uint32_t>(hi);
        sets.push_back(std::move(cs));
    }
    void end() {
        if (stack.back().tag == Tag::Manufacturer) {
            profile.manufacturer = trim(stack.back().text);
            if (!metadata_ok(profile.manufacturer)) { fail("invalid manufacturer metadata"); return; }
        }
        stack.pop_back();
    }
    void chars(const XML_Char* value, int len) {
        if (stack.empty() || stack.back().tag != Tag::Manufacturer) return;
        auto& text = stack.back().text;
        if (len < 0 || static_cast<std::size_t>(len) > kMaxMetadata - text.size()) {
            fail("manufacturer metadata exceeds limit"); return;
        }
        text.append(value, static_cast<std::size_t>(len));
    }
};
// Catch exceptions inside C callbacks; the parser never unwinds through C.
template <class F> void callback(void* userdata, F fn) noexcept {
    auto& p = *static_cast<Parse*>(userdata);
    // Expat may dispatch the end of a self-closing tag even after an
    // abort from its start handler. Never touch the partial stack then.
    if (p.aborted) return;
    try { fn(p); } catch (...) { p.aborted = true; XML_StopParser(p.parser, XML_FALSE); }
}
void XMLCALL start_element(void* u, const XML_Char* name, const XML_Char** attrs) {
    callback(u, [&](Parse& p) { p.start(name, attrs); });
}
void XMLCALL end_element(void* u, const XML_Char*) { callback(u, [](Parse& p) { p.end(); }); }
void XMLCALL chars(void* u, const XML_Char* s, int len) {
    callback(u, [&](Parse& p) { p.chars(s, len); });
}
void XMLCALL doctype(void* u, const XML_Char*, const XML_Char*, const XML_Char*, int) {
    callback(u, [](Parse& p) { p.fail("DTD/entity declarations are forbidden"); });
}
int XMLCALL external_entity(XML_Parser, const XML_Char*, const XML_Char*, const XML_Char*, const XML_Char*) {
    return XML_STATUS_ERROR; // never resolve files, entities, URLs or schemas
}

int channel_count_label(std::string_view label) {
    // A numeric mode (e.g. "2") is an identifier, not a channel count.
    const auto s = lower(label);
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] < '0' || s[i] > '9') continue;
        const auto first = i;
        while (i < s.size() && s[i] >= '0' && s[i] <= '9') ++i;
        const auto end = i;
        while (i < s.size() && s[i] == ' ') ++i;
        const auto tail = std::string_view(s).substr(i);
        int count = 0;
        if (tail.starts_with("ch") && integer(std::string_view(s).substr(first, end - first), count, 1, 1000000)) {
            const auto delim = tail.find_first_of(" _-()/[]");
            const auto token = tail.substr(0, delim);
            if (token == "ch" || token == "channel" || token == "channels") return count;
        }
        if (i == s.size()) break;
        --i;
    }
    return -1;
}

bool parse_type(const std::string& data, FixtureProfile& out, std::string& error,
                std::vector<std::string>& warnings) {
    std::unique_ptr<std::remove_pointer_t<XML_Parser>, decltype(&XML_ParserFree)> parser(
        XML_ParserCreateNS(nullptr, kNsSeparator), XML_ParserFree);
    if (!parser) { error = "cannot allocate XML parser"; return false; }
    Parse p;
    p.parser = parser.get();
    XML_SetUserData(p.parser, &p);
    XML_SetElementHandler(p.parser, start_element, end_element);
    XML_SetCharacterDataHandler(p.parser, chars);
    XML_SetStartDoctypeDeclHandler(p.parser, doctype);
    XML_SetExternalEntityRefHandler(p.parser, external_entity);
    XML_SetParamEntityParsing(p.parser, XML_PARAM_ENTITY_PARSING_NEVER);
    if (XML_Parse(p.parser, data.data(), static_cast<int>(data.size()), XML_TRUE) != XML_STATUS_OK) {
        error = p.error.empty() ? std::string("invalid XML: ") + XML_ErrorString(XML_GetErrorCode(p.parser)) : p.error;
#if XML_MAJOR_VERSION > 2 || (XML_MAJOR_VERSION == 2 && XML_MINOR_VERSION >= 9)
        error += " (line " + std::to_string(XML_GetCurrentLineNumber64(p.parser)) + ")";
#else
        error += " (line " + std::to_string(XML_GetCurrentLineNumber(p.parser)) + ")";
#endif
        return false;
    }
    if (!p.types && p.fixtures) { error = "Fixture instance export, not FixtureType library XML"; return false; }
    if (p.types != 1 || p.fixtures || p.module_lists != 1 || p.modules != 1 ||
        p.instance_lists != 1 || p.instances != 1 || p.profile.slots.empty()) {
        error = "one top-level FixtureType with one physical Module, one Instance, and explicit ChannelType positions is required";
        return false;
    }
    if (p.module_index != p.instance_module) { error = "Instance references a different Module index"; return false; }
    for (const auto& slot : p.profile.slots) {
        if (auto reason = validate_fixture_channel_semantics(slot.semantics, slot.native_max()); !reason.empty()) {
            error = slot.name + ": " + reason; return false;
        }
    }
    p.profile.name = "XML:" + id_part(p.profile.manufacturer) + "|" + id_part(p.profile.display_name) + "|" + id_part(p.profile.mode);
    p.profile.imported = true;
    const auto validation = validate_fixture_profiles({p.profile});
    if (!validation.ok) { error = validation.message; return false; }
    std::sort(p.profile.slots.begin(), p.profile.slots.end(), [](const auto& a, const auto& b) { return a.offset < b.offset; });
    for (const auto& field : p.ignored_fields)
        warnings.push_back("declared field not interpreted: " + field);
    out = std::move(p.profile);
    return true;
}
} // namespace

FixtureLibraryScan scan_fixture_library(const fs::path& directory) {
    FixtureLibraryScan scan;
    std::error_code ec;
    auto status = fs::symlink_status(directory, ec);
    if (ec || !fs::is_directory(status)) {
        scan.ok = false;
        scan.diagnostics.emplace_back("fixture library directory not found or not a real directory");
        return scan;
    }
    std::vector<fs::path> paths;
    fs::recursive_directory_iterator it(directory, fs::directory_options::none, ec), end;
    for (; !ec && it != end; it.increment(ec)) {
        if (paths.size() >= kMaxEntries) {
            scan.ok = false;
            scan.diagnostics.emplace_back("fixture library exceeds 32768 entries; scan refused");
            return scan;
        }
        // The default recursive iterator never follows directory symlinks.
        // Reject excess nesting instead of presenting a truncated library.
        if (it.depth() >= kMaxDirectoryDepth) {
            scan.ok = false;
            scan.diagnostics.emplace_back("fixture library exceeds 8 directory levels; scan refused");
            return scan;
        }
        paths.push_back(it->path().lexically_relative(directory));
    }
    if (ec) { scan.ok = false; scan.diagnostics.emplace_back("cannot enumerate fixture library directory"); return scan; }
    std::sort(paths.begin(), paths.end());
    std::map<std::string, std::vector<FixtureProfile>> candidates;
    std::size_t total_bytes = 0, total_slots = 0, total_semantics = 0;
    for (const auto& path : paths) {
        const auto file = path.generic_string();
        const auto extension = lower(path.extension().string());
        if (extension == ".html" || extension == ".htm") {
            scan.diagnostics.push_back(file + ": skipped HTML report, not a FixtureType XML");
            continue;
        }
        if (extension == ".xmlp") {
            scan.diagnostics.push_back(file + ": packed MA2 Fixture Type XMLP format not supported; export a plain FixtureType XML");
            continue;
        }
        if (extension != ".xml") continue;
        std::string data, error;
        FixtureProfile profile;
        if (!read_file(directory, path, data, error)) {
            scan.diagnostics.push_back(file + ": " + error);
            continue;
        }
        total_bytes += data.size();
        if (total_bytes > kMaxTotalBytes) {
            scan.ok = false;
            scan.diagnostics.emplace_back("fixture library exceeds 256 MiB XML total; scan refused");
            return scan;
        }
        std::vector<std::string> warnings;
        if (!parse_type(data, profile, error, warnings)) {
            scan.diagnostics.push_back(file + ": " + error);
            if (error == "Fixture instance export, not FixtureType library XML")
                scan.instances.push_back({file, inspect_fixture_instance_xml(data)});
            continue;
        }
        for (const auto& warning : warnings) scan.diagnostics.push_back(file + ": " + warning);
        total_semantics += profile.virtual_dimmer_semantics.functions.size();
        for (const auto& fn : profile.virtual_dimmer_semantics.functions) total_semantics += fn.sets.size();
        for (const auto& slot : profile.slots) {
            total_semantics += slot.semantics.functions.size();
            for (const auto& f : slot.semantics.functions) total_semantics += f.sets.size();
        }
        if (total_semantics > kMaxSemanticEntries) {
            scan.ok = false;
            scan.diagnostics.emplace_back("fixture library exceeds channel function/set total; scan refused");
            return scan;
        }
        total_slots += profile.slots.size();
        if (total_slots > kMaxTotalSlots) {
            scan.ok = false;
            scan.diagnostics.emplace_back("fixture library exceeds 262144 attribute slots; scan refused");
            return scan;
        }
        profile.source = file;
        std::set<int> counts;
        for (const auto& label : {profile.display_name, profile.mode}) {
            const int count = channel_count_label(label);
            if (count >= 0 && count != profile.footprint() && counts.insert(count).second) {
                scan.diagnostics.push_back(file + ": channel-count label says " + std::to_string(count) +
                    ", explicit DMX offsets occupy " + std::to_string(profile.footprint()) +
                    "; using explicit offsets, no channels invented");
            }
        }
        candidates[profile.name].push_back(std::move(profile));
    }
    for (auto& [id, profiles] : candidates) {
        if (profiles.size() == 1) scan.profiles.push_back(std::move(profiles.front()));
        else for (const auto& profile : profiles)
            scan.diagnostics.push_back(profile.source + ": duplicate fixture type identity " + id + "; all conflicting files skipped");
    }
    return scan;
}

} // namespace gma2port
