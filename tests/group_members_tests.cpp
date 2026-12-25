// §B4: decoding a GROUP record's fixture list.
//
// The layout was measured on two real shows, but a measured layout needs a test of its own, because
// the failures that matter here are SILENT: a wrong offset yields a plausible array and the pool then
// selects the wrong fixtures. Every case below therefore asserts either the exact fixture list or an
// empty one, never "some numbers came back".
#include "gma2port/show_summary.hpp"
#include "gma2port/show_load.hpp"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {

int failures = 0;

void check(bool condition, const char* what) {
  if (!condition) {
    std::printf("FAIL: %s\n", what);
    ++failures;
  }
}

// Builds bytes the way a real class-75 body lays them out: some header, the name text, then a 32-bit
// count and that many 32-bit ids.
std::vector<std::byte> record_with(const std::string& name, const std::vector<std::uint32_t>& ids,
                                  std::size_t header = 52, std::size_t tail = 4) {
  std::vector<std::byte> bytes(header + name.size() + 4 + ids.size() * 4 + tail);
  for (std::size_t i = 0; i < header; ++i)
    bytes[i] = std::byte{0xAB};
  for (std::size_t i = 0; i < name.size(); ++i)
    bytes[header + i] = static_cast<std::byte>(static_cast<unsigned char>(name[i]));
  std::size_t p = header + name.size();
  const auto put = [&](std::uint32_t v) {
    for (int i = 0; i < 4; ++i) {
      bytes[p + static_cast<std::size_t>(i)] =
          static_cast<std::byte>((v >> (8 * i)) & 0xFFu);
    }
    p += 4;
  };
  put(static_cast<std::uint32_t>(ids.size()));
  for (const auto id : ids)
    put(id);
  return bytes;
}

// Generated absolute-endpoint records with independent sparse slot/name choices.
using Bytes=std::vector<std::byte>;
struct Node {unsigned cls=0;Bytes body;std::vector<Node> children;bool has_children=true;};
void put(Bytes&b,std::uint64_t n,unsigned width=4){for(unsigned i=0;i<width;++i)b.emplace_back(static_cast<std::byte>(n>>(i*8)));}
void patch_word(Bytes&b,std::size_t p,std::uint64_t n,unsigned width=4){for(unsigned i=0;i<width;++i)b.at(p+i)=static_cast<std::byte>(n>>(i*8));}
void emit(Bytes&b,const Node&n){put(b,n.cls);if(!n.cls)return;auto ep=b.size();put(b,0,8);b.insert(b.end(),n.body.begin(),n.body.end());if(n.has_children){put(b,n.children.size());for(auto&c:n.children)emit(b,c);}patch_word(b,ep,b.size(),8);}
Node grp(std::string name,std::vector<unsigned> refs){Node n{75,Bytes(48),{},false};put(n.body,name.size());for(char c:name)n.body.emplace_back(static_cast<std::byte>(c));put(n.body,refs.size());for(auto r:refs)put(n.body,r);n.body.resize(n.body.size()+12);return n;}
Node fixture(unsigned identity,unsigned addr){Node ch{47,Bytes(32),{},false};patch_word(ch.body,28,addr-1);Node sub{46,Bytes(40),{ch}};patch_word(sub.body,28,0x90);patch_word(sub.body,32,identity);patch_word(sub.body,36,identity);return {45,Bytes(28),{sub}};}
gma2::Container sparse_case(bool invalid=false,bool ambiguous=false){Bytes b;for(char c:std::string("MA DATA"))b.emplace_back(static_cast<std::byte>(c));b.emplace_back(std::byte{});put(b,0x03093f0b);std::vector<Node> slots(16);slots[2]=grp("Same",{700,103});slots[7]=grp("Same",{103});slots[10]=grp("Missing",{700,204});slots[14]=grp("Broken",{999});if(invalid)slots[14].body.pop_back();emit(b,{73,Bytes(24),{{74,Bytes(32),slots}}});emit(b,fixture(700,20));emit(b,fixture(103,5));if(ambiguous)emit(b,fixture(700,40));return {gma2::parse_header(b),std::move(b),false};}
void sparse_native(){
 auto c=sparse_case(true);gma2port::ShowSummary out;
 auto old=c;patch_word(old.bytes,8,0x03093c26);old.version=gma2::parse_header(old.bytes);
 check(gma2port::decode_native_group_pool(old,out)&&out.groups.size()==3,"second measured version 3.9.60 sparse group shape");
 check(gma2port::decode_native_group_pool(c,out),"valid pool framing with malformed individual slot");
 check(out.groups.size()==3&&out.groups[0].number=="3"&&out.groups[1].number=="8"&&out.groups[0].name==out.groups[1].name&&out.groups[2].number=="11","hole and duplicate-label identities");
 check(out.group_subfixture_ids.at(3)==std::vector<std::uint32_t>({700,103}),"ordered group raw refs");
 gma2port::PatchTable patch;check(patch.set({81,1,20,1})&&patch.set({19,1,5,1}),"test patch");
 gma2port::Programmer programmer;auto tree=gma2::build_tree(c);
 check(gma2port::install_native_groups(programmer,out,patch,c,tree)==2,"two safe groups installed");
 check(programmer.group_members(3)==std::vector<int>({81,19})&&programmer.group_members(8)==std::vector<int>({19})&&programmer.group_members(11).empty(),"resolve internal refs to explicit patched fixture numbers or refuse whole group");
 check(programmer.group_label(3)=="Same"&&programmer.group_label(8)=="Same","group labels independent");
 c=sparse_case(true,true);tree=gma2::build_tree(c);check(gma2port::decode_native_group_pool(c,out),"duplicate-owner pool still structurally valid");
 check(gma2port::install_native_groups(programmer,out,patch,c,tree)==1&&programmer.group_members(3).empty(),"ambiguous repeated internal ID never selects wrong fixture; prior groups cleared");
 c=sparse_case();patch_word(c.bytes,16,0,8);bool rejected=false;try{rejected=!gma2port::decode_native_group_pool(c,out);}catch(const std::exception&){rejected=true;}check(rejected&&out.groups.empty(),"bad record endpoint refuses whole pool");
}

} // namespace

int main() {
  sparse_native();
  // The exact case a real show produces: group "RGB row 4" with four fixtures. The header size is
  // deliberately NOT 52 here, so a decoder that hardcoded the measured offset fails this test.
  {
    const std::string name = "RGB row 4";
    const auto bytes = record_with(name, {49u, 50u, 51u, 52u}, 61);
    const auto got = gma2port::decode_group_members(bytes, 0, bytes.size(), name);
    check(got == std::vector<int>({49, 50, 51, 52}),
          "a group whose name sits at a non-52 header still yields its fixtures in order");
  }
  // Order matters: a group is an ordered selection and the command line replays it in that order.
  {
    const std::string name = "RGB row1";
    const auto bytes = record_with(name, {36u, 42u, 43u, 38u});
    const auto got = gma2port::decode_group_members(bytes, 0, bytes.size(), name);
    check(got == std::vector<int>({36, 42, 43, 38}), "the show's own order is preserved, not sorted");
  }
  // A record whose array runs past its end must NOT be truncated to a shorter plausible list: a group
  // missing its last fixtures is a selection the user did not ask for.
  {
    const std::string name = "All";
    const auto bytes = record_with(name, {14u, 15u, 16u});
    // The last id's final byte must be outside the record: cut one byte off the array itself, not the
    // tail, otherwise the array still fits and the case tests nothing.
    const auto got =
        gma2port::decode_group_members(bytes, 0, bytes.size() - 5, name);
    check(got.empty(), "an id array that does not fit inside the record yields nothing");
  }
  // A count claiming more ids than the record can hold.
  {
    auto bytes = record_with("spot", {24u, 25u});
    // overwrite the count with 900
    const std::size_t p = 52 + 4;
    for (int i = 0; i < 4; ++i)
      bytes[p + static_cast<std::size_t>(i)] =
          static_cast<std::byte>((900u >> (8 * i)) & 0xFFu);
    const auto got = gma2port::decode_group_members(bytes, 0, bytes.size(), "spot");
    check(got.empty(), "an impossible count is refused rather than read out of bounds");
  }
  // Zero is a legal "no fixtures" answer and must not become a one-element list containing garbage.
  {
    const auto bytes = record_with("empty", {});
    const auto got = gma2port::decode_group_members(bytes, 0, bytes.size(), "empty");
    check(got.empty(), "a group with no ids yields an empty list");
  }
  // An id of 0 is not a fixture number; accepting it would select a phantom fixture.
  {
    const auto bytes = record_with("bogus", {0u, 7u});
    const auto got = gma2port::decode_group_members(bytes, 0, bytes.size(), "bogus");
    check(got.empty(), "an id of 0 invalidates the list instead of selecting fixture 0");
  }
  // A name that is not inside the payload at all: the record is not a group body in the shape we know.
  {
    const auto bytes = record_with("Real", {1u, 2u});
    const auto got = gma2port::decode_group_members(bytes, 0, bytes.size(), "NotPresent");
    check(got.empty(), "a name absent from the payload yields nothing");
  }
  // An empty name must not match at offset 0 and then read the header as a count.
  {
    const auto bytes = record_with("x", {1u});
    const auto got = gma2port::decode_group_members(bytes, 0, bytes.size(), "");
    check(got.empty(), "an empty name is refused before it can match everything");
  }

  if (failures == 0)
    std::printf("ok: group membership is decoded only when the whole array fits, in the show's order\n");
  return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
