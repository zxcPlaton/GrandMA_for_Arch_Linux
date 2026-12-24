#include "gma2port/fixture_instance_import.hpp"
#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>

using namespace gma2port;
namespace fs = std::filesystem;
struct Temp {
    fs::path dir;
    Temp() {
        std::string pattern=(fs::temp_directory_path()/"fixture-instance-test-XXXXXX").string();
        auto* p=::mkdtemp(pattern.data()); assert(p); dir=p;
    }
    ~Temp(){std::error_code ec; fs::remove_all(dir,ec);}
    FixtureInstanceResult inspect(const std::string& xml) {
        const auto file=dir/"instance.xml";
        {std::ofstream out(file); out << xml; assert(out.good());}
        return inspect_fixture_instance(file);
    }
};
std::string fixture(std::string type="Synthetic", std::string address="513") {
    return "<Fixture index='4' name='Fixture A' fixture_id='12' channel_id='0'>"
           "<FixtureType name='"+type+"'><No>17</No></FixtureType>"
           "<SubFixture index='0' react_to_grandmaster='1'><Patch><Address>"+address+
           "</Address></Patch><AbsolutePosition><Location x='0'/></AbsolutePosition>"
           "<Channel index='0'/><Channel index='1'/></SubFixture></Fixture>";
}
int main() {
    Temp t;
    const auto root=[](const std::string& content){return
        "<MA xmlns='http://schemas.malighting.de/grandma2/xml/MA'><Info/>"+content+"</MA>";};
    auto r=t.inspect(root(fixture()));
    const auto in_memory = inspect_fixture_instance_xml(root(fixture()));
    assert(in_memory.ok && in_memory.instance.patch_address == r.instance.patch_address &&
           in_memory.instance.fixture_type_name == r.instance.fixture_type_name);
    const auto diagnostic = fixture_instance_inspection_diagnostic(in_memory);
    assert(diagnostic.find("raw patch address 513 (Universe 2 Address 1)") != std::string::npos);
    assert(diagnostic.find("not a footprint") != std::string::npos);
    assert(diagnostic.find("no patch applied") != std::string::npos);
    const auto aborted = inspect_fixture_instance_xml("<MA><Fixture/></MA>");
    assert(!aborted.ok && aborted.error == "missing or invalid fixture name");
    assert(fixture_instance_inspection_diagnostic(aborted).find("refused") != std::string::npos);
    assert(!inspect_fixture_instance_xml(std::string(2*1024*1024+1,' ')).ok);
    assert(!inspect_fixture_instance_xml("<!DOCTYPE MA><MA/>").ok);
    assert(r.ok && r.instance.name=="Fixture A" && r.instance.fixture_id==12 && r.instance.channel_id==0);
    assert(r.instance.fixture_index==4 && r.instance.fixture_type_no==17 && r.instance.fixture_type_name=="Synthetic");
    assert(r.instance.patch_address==513 && r.instance.channel_records==2);
    assert(!r.instance.unsupported_metadata.empty());
    assert(resolve_fixture_instance_type(r.instance).status==FixtureInstanceTypeStatus::Missing);
    FixtureProfile p;
    p.name="XML:SYNTHETIC|A|ONE"; p.display_name="Synthetic"; p.imported=true; p.slots={{"dim",0}};
    assert(register_fixture_profiles({p}).ok);
    auto match=resolve_fixture_instance_type(r.instance);
    assert(match.status==FixtureInstanceTypeStatus::Unique && match.profile_id==p.name);
    p.name="XML:SYNTHETIC|B|TWO";
    assert(register_fixture_profiles({p}).ok);
    assert(resolve_fixture_instance_type(r.instance).status==FixtureInstanceTypeStatus::Ambiguous);
    assert(!t.inspect(root(fixture()+fixture())).ok);
    assert(!t.inspect(root(fixture("Synthetic","1<X/>2"))).ok);
    const auto unpatched = t.inspect(root(fixture("Synthetic","0")));
    assert(unpatched.ok && unpatched.instance.patch_address == 0);
    assert(fixture_instance_inspection_diagnostic(unpatched).find("raw patch address 0 (unpatched)") != std::string::npos);
    assert(!t.inspect(root(fixture("Synthetic","999999999999999"))).ok);
    assert(!t.inspect("<MA><FixtureType name='Type library'/></MA>").ok);
    assert(!t.inspect("<!DOCTYPE MA SYSTEM 'file:///etc/passwd'>"+root(fixture())).ok);
    auto multiple=fixture();
    multiple.insert(multiple.find("</Fixture>"),"<SubFixture index='1'/>");
    assert(!t.inspect(root(multiple)).ok);
    auto duplicated=fixture();
    duplicated.insert(duplicated.find("</Patch>"),"<Address>2</Address>");
    assert(!t.inspect(root(duplicated)).ok);
    assert(!t.inspect(root(fixture())+"<extra/>").ok);
    assert(!t.inspect("<MA xmlns='urn:unknown'>"+fixture()+"</MA>").ok);
    assert(!t.inspect(root(fixture())+std::string(2*1024*1024,' ')).ok);
    fs::create_symlink(t.dir/"instance.xml",t.dir/"link.xml");
    assert(!inspect_fixture_instance(t.dir/"link.xml").ok);
    std::cout << "ok: single-instance XML metadata, no channel inference, unique/ambiguous type candidate, bounded refusal\n";
}
