#include "gma2port/fixture_instance_import.hpp"
#include <expat.h>
#include <algorithm>
#include <array>
#include <charconv>
#include <cctype>
#include <limits>
#include <memory>
#include <string_view>
#include <type_traits>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace gma2port {
namespace {
constexpr std::size_t kMaxBytes = 2 * 1024 * 1024, kMaxDepth = 32, kMaxNodes = 16384;
constexpr std::string_view kNs = "http://schemas.malighting.de/grandma2/xml/MA";
constexpr char kSep = '\x1f';

std::string_view local(std::string_view name, std::string_view expected_ns) {
    const auto sep = name.find(kSep);
    if (sep == std::string_view::npos)
        return expected_ns.empty() ? name : std::string_view{};
    return name.substr(0, sep) == expected_ns ? name.substr(sep + 1) : std::string_view{};
}
std::string_view attr(const XML_Char** attrs, std::string_view key) {
    for (std::size_t i = 0; attrs[i]; i += 2)
        if (key == attrs[i]) return attrs[i+1];
    return {};
}
bool number(std::string_view text, std::uint32_t& out) {
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front()))) text.remove_prefix(1);
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back()))) text.remove_suffix(1);
    if (text.empty()) return false;
    const auto end = text.data() + text.size();
    const auto parsed = std::from_chars(text.data(), end, out);
    return parsed.ec == std::errc{} && parsed.ptr == end;
}
bool metadata(std::string_view text) {
    return !text.empty() && text.size() <= 256 &&
           std::none_of(text.begin(), text.end(), [](unsigned char ch){ return ch < 32 || ch == 127; });
}
std::string fold(std::string text) {
    for (char& ch : text) if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
    return text;
}

struct State {
    XML_Parser parser = nullptr;
    FixtureInstanceResult result;
    std::vector<std::string> path;
    std::string ns, text;
    std::size_t nodes = 0;
    bool aborted = false;
    bool fixture = false, type = false, no = false, sub = false, patch = false, address = false;
    void fail(const char* msg) {
        if (aborted) return;
        aborted = true;
        result.error = msg;
        XML_StopParser(parser, XML_FALSE);
    }
    void abort_exception() noexcept {
        aborted = true;
        XML_StopParser(parser, XML_FALSE);
    }
    void note(const char* msg) {
        auto& notes = result.instance.unsupported_metadata;
        if (std::find(notes.begin(), notes.end(), msg) == notes.end()) notes.emplace_back(msg);
    }
    bool at(std::initializer_list<std::string_view> p) const {
        return path.size() == p.size() && std::equal(path.begin(), path.end(), p.begin());
    }
    bool unique(bool& flag) {
        if (flag) { fail("multiple instances or duplicate required elements"); return false; }
        flag = true; return true;
    }
    bool attrs_number(const XML_Char** attrs, const char* key, std::uint32_t& out) {
        if (!number(attr(attrs, key), out)) { fail("missing or invalid numeric instance field"); return false; }
        return true;
    }
    void attrs_check(const XML_Char** attrs, std::initializer_list<std::string_view> supported) {
        for (std::size_t i=0; attrs[i]; i+=2)
            if (std::find(supported.begin(), supported.end(), attrs[i]) == supported.end())
                note("additional XML attributes are not interpreted");
    }
    void start(std::string_view raw, const XML_Char** attrs) {
        if (++nodes > kMaxNodes || path.size() >= kMaxDepth) { fail("XML resource limit exceeded"); return; }
        if (path.empty()) {
            const auto sep = raw.find(kSep);
            ns = sep == std::string_view::npos ? "" : std::string(raw.substr(0,sep));
            if ((!ns.empty() && ns != kNs) || local(raw,ns) != "MA") { fail("not an MA2 XML root"); return; }
        }
        if (at({"MA","Fixture","FixtureType","No"}) ||
            at({"MA","Fixture","SubFixture","Patch","Address"})) {
            fail("numeric instance field contains nested elements"); return;
        }
        const auto name = local(raw,ns);
        if (name.empty()) { fail("foreign element namespace"); return; }
        path.emplace_back(name);
        auto& i = result.instance;
        if (at({"MA"})) return;
        if (at({"MA","Info"})) { note("show provenance is not imported"); return; }
        if (at({"MA","Fixture"})) {
            if (!unique(fixture)) return;
            if (!metadata(attr(attrs,"name"))) { fail("missing or invalid fixture name"); return; }
            i.name = attr(attrs,"name");
            if (!attrs_number(attrs,"index",i.fixture_index) ||
                !attrs_number(attrs,"fixture_id",i.fixture_id) ||
                !attrs_number(attrs,"channel_id",i.channel_id)) return;
            if (i.fixture_id == 0 && i.channel_id == 0) { fail("fixture has no usable public ID"); return; }
            attrs_check(attrs,{"index","name","fixture_id","channel_id"});
        } else if (at({"MA","Fixture","FixtureType"})) {
            if (!unique(type)) return;
            if (!metadata(attr(attrs,"name"))) { fail("missing or invalid referenced type name"); return; }
            i.fixture_type_name = attr(attrs,"name");
            attrs_check(attrs,{"name"});
        } else if (at({"MA","Fixture","FixtureType","No"})) {
            if (!unique(no)) return;
            text.clear(); attrs_check(attrs,{});
        } else if (at({"MA","Fixture","SubFixture"})) {
            if (!unique(sub)) return;
            if (!attrs_number(attrs,"index",i.subfixture_index)) return;
            if (i.subfixture_index != 0) { fail("unsupported subfixture index"); return; }
            attrs_check(attrs,{"index"});
        } else if (at({"MA","Fixture","SubFixture","Patch"})) {
            if (!unique(patch)) return;
            attrs_check(attrs,{});
        } else if (at({"MA","Fixture","SubFixture","Patch","Address"})) {
            if (!unique(address)) return;
            text.clear(); attrs_check(attrs,{});
        } else if (at({"MA","Fixture","SubFixture","Channel"})) {
            ++i.channel_records;
            note("channel records are not a physical channel map");
        } else if (at({"MA","Fixture","SubFixture","AbsolutePosition"})) {
            note("position, rotation and scaling are not imported");
        } else {
            // Unknown branches cannot smuggle required fields or additional
            // instances. Reject structural names in unexpected locations.
            if (name == "Fixture" || name == "FixtureType" || name == "SubFixture" ||
                name == "No" || name == "Patch" || name == "Address" || name == "MA") {
                fail("unexpected instance structure"); return;
            }
            if (path.size() == 2) { fail("unsupported top-level export content"); return; }
            note("additional XML metadata is not interpreted");
        }
    }
    void chars(const char* data, int len) {
        if (at({"MA","Fixture","FixtureType","No"}) ||
            at({"MA","Fixture","SubFixture","Patch","Address"})) {
            if (text.size() + static_cast<std::size_t>(len) > 64) { fail("numeric text exceeds limit"); return; }
            text.append(data,static_cast<std::size_t>(len));
        }
    }
    void end() {
        if (at({"MA","Fixture","FixtureType","No"})) {
            if (!number(text,result.instance.fixture_type_no)) fail("invalid referenced type number");
        } else if (at({"MA","Fixture","SubFixture","Patch","Address"})) {
            if (!number(text,result.instance.patch_address) || result.instance.patch_address > 65535u * 512u) fail("unsupported patch address number");
        }
        if (!path.empty()) path.pop_back();
    }
};
template<class F> void guarded(State* s,F f) noexcept {
    // Expat may dispatch an end callback even after StopParser on an empty
    // element's start callback; do not mutate a failed or incomplete stack.
    if (s->aborted) return;
    try { f(); } catch (...) { s->abort_exception(); }
}
void XMLCALL start(void* ctx,const XML_Char* name,const XML_Char** attrs) {
    auto* s = static_cast<State*>(ctx); guarded(s,[&]{s->start(name,attrs);});
}
void XMLCALL end(void* ctx,const XML_Char*) {
    auto* s = static_cast<State*>(ctx); guarded(s,[&]{s->end();});
}
void XMLCALL chars(void* ctx,const XML_Char* text,int len) {
    auto* s = static_cast<State*>(ctx); guarded(s,[&]{s->chars(text,len);});
}
void XMLCALL dtd(void* ctx,const XML_Char*,const XML_Char*,const XML_Char*,int) {
    auto* s = static_cast<State*>(ctx); guarded(s,[&]{s->fail("DTD/entity declarations are forbidden");});
}
int XMLCALL external(XML_Parser,const XML_Char*,const XML_Char*,const XML_Char*,const XML_Char*) {
    return XML_STATUS_ERROR;
}
struct File {
    int fd;
    ~File(){ if(fd>=0) close(fd); }
};
} // namespace

FixtureInstanceResult inspect_fixture_instance(const std::filesystem::path& file) {
    File input{open(file.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK)};
    struct stat sb{};
    if (input.fd < 0 || fstat(input.fd,&sb) != 0 || !S_ISREG(sb.st_mode) ||
        sb.st_size < 0 || static_cast<std::uintmax_t>(sb.st_size) > kMaxBytes)
        return {false,{},"unreadable, nonregular, symlink or oversized instance file"};
    std::array<char,8192> buffer{};
    std::string xml;
    for (;;) {
        const auto n=read(input.fd,buffer.data(),buffer.size());
        if (n<0 || xml.size() + static_cast<std::size_t>(n)>kMaxBytes)
            return {false,{},"instance file read or size limit failure"};
        if(n==0) break;
        xml.append(buffer.data(),static_cast<std::size_t>(n));
    }
    return inspect_fixture_instance_xml(xml);
}

FixtureInstanceResult inspect_fixture_instance_xml(std::string_view xml) {
    if (xml.empty() || xml.size() > kMaxBytes)
        return {false,{},"empty or oversized instance XML"};
    State state;
    std::unique_ptr<std::remove_pointer_t<XML_Parser>, decltype(&XML_ParserFree)> parser(
        XML_ParserCreateNS(nullptr,kSep), XML_ParserFree);
    if (!parser) return {false,{},"XML parser allocation failed"};
    state.parser=parser.get();
    XML_SetUserData(parser.get(),&state);
    XML_SetElementHandler(parser.get(),start,end);
    XML_SetCharacterDataHandler(parser.get(),chars);
    XML_SetStartDoctypeDeclHandler(parser.get(),dtd);
    XML_SetExternalEntityRefHandler(parser.get(),external);
    XML_SetParamEntityParsing(parser.get(),XML_PARAM_ENTITY_PARSING_NEVER);
    if (XML_Parse(parser.get(),xml.data(),static_cast<int>(xml.size()),XML_TRUE)==XML_STATUS_ERROR ||
        state.aborted)
        return {false,{},state.result.error.empty() ? "invalid or aborted XML" : state.result.error};
    if (!state.fixture || !state.type || !state.no || !state.sub || !state.patch || !state.address)
        return {false,{},"missing required single-fixture type or patch metadata"};
    state.result.ok=true;
    return state.result;
}

FixtureInstanceTypeMatch resolve_fixture_instance_type(const FixtureInstanceInspection& instance) {
    const auto name=fold(instance.fixture_type_name);
    if(name.empty()) return {};
    FixtureInstanceTypeMatch result;
    for(const auto& p:all_profiles()) {
        if (fold(p.name)!=name && (!p.imported || fold(p.display_name)!=name)) continue;
        if(result.status==FixtureInstanceTypeStatus::Unique) return {FixtureInstanceTypeStatus::Ambiguous,{}};
        result={FixtureInstanceTypeStatus::Unique,p.name};
    }
    return result;
}

std::string fixture_instance_inspection_diagnostic(const FixtureInstanceResult& result) {
    if (!result.ok)
        return "Fixture instance inspection refused: " + result.error;
    const auto& i = result.instance;
    const auto match = resolve_fixture_instance_type(i);
    std::string out = "Fixture instance '" + i.name + "' (Fixture ID " +
        std::to_string(i.fixture_id) + ", Channel ID " + std::to_string(i.channel_id) +
        ", source index " + std::to_string(i.fixture_index) +
        "); referenced type '" + i.fixture_type_name + "' (source No " +
        std::to_string(i.fixture_type_no) + "); subfixture " + std::to_string(i.subfixture_index) +
        ", raw patch address " + std::to_string(i.patch_address) +
        (i.patch_address == 0 ? " (unpatched)" :
          " (Universe " + std::to_string((i.patch_address - 1) / 512 + 1) +
          " Address " + std::to_string((i.patch_address - 1) % 512 + 1) + ")") + ", " +
        std::to_string(i.channel_records) + " channel records (not a footprint)";
    if (match.status == FixtureInstanceTypeStatus::Unique)
        out += "; type candidate '" + match.profile_id + "' (mode not verified)";
    else if (match.status == FixtureInstanceTypeStatus::Ambiguous)
        out += "; referenced type matches multiple registered profiles";
    else
        out += "; referenced type not found in registry";
    for (const auto& note : i.unsupported_metadata)
        out += "; " + note;
    out += "; inspection only, no patch applied";
    return out;
}

} // namespace gma2port
