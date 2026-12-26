#include "gma2port/stage6_show_state.hpp"
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <sstream>
#include <vector>
#include <zlib.h>
using namespace gma2port;
namespace {
using Bytes=std::vector<std::byte>;
void u(Bytes& b,std::uint64_t v,unsigned n=4){for(unsigned i=0;i<n;++i)b.push_back(std::byte((v>>(i*8))&255U));}
void put(Bytes&b,std::size_t p,std::uint64_t v,unsigned n=4){for(unsigned i=0;i<n;++i)b.at(p+i)=std::byte((v>>(i*8))&255U);}
void be(Bytes& b,std::uint32_t x){for(int i=3;i>=0;--i)b.push_back(std::byte((x>>(i*8))&255U));}
void chunk(Bytes& b,const char* tag,const Bytes& p){be(b,static_cast<std::uint32_t>(p.size()));const auto start=b.size();for(int i=0;i<4;++i)b.push_back(std::byte(static_cast<unsigned char>(tag[i])));b.insert(b.end(),p.begin(),p.end());const auto crc=crc32(0,reinterpret_cast<const Bytef*>(b.data()+start),static_cast<uInt>(p.size()+4));be(b,static_cast<std::uint32_t>(crc));}
Bytes png(){Bytes b{std::byte{137},std::byte{80},std::byte{78},std::byte{71},std::byte{13},std::byte{10},std::byte{26},std::byte{10}};Bytes hdr;be(hdr,1);be(hdr,1);for(auto v:{8,2,0,0,0})hdr.push_back(std::byte(v));chunk(b,"IHDR",hdr);const std::array<unsigned char,4> pixels{0,31,99,123};Bytes packed(50);uLongf n=packed.size();assert(compress2(reinterpret_cast<Bytef*>(packed.data()),&n,pixels.data(),pixels.size(),1)==Z_OK);packed.resize(static_cast<std::size_t>(n));chunk(b,"IDAT",packed);chunk(b,"IEND",{});return b;}
gma2::Container direct_channel_page(){Bytes b;for(char c:std::string("MA DATA"))b.push_back(std::byte(c));b.push_back(std::byte{0});u(b,0x03093f0b);u(b,103);const auto root=b.size();u(b,0,8);b.resize(b.size()+32);u(b,2);u(b,104);const auto page=b.size();u(b,0,8);b.resize(b.size()+32);u(b,0);u(b,30);for(unsigned i=0;i<30;++i)u(b,i==6?16:0xffffffffu);u(b,0);u(b,0);put(b,page,b.size(),8);u(b,0);put(b,root,b.size(),8);return {gma2::parse_header(b),std::move(b),false};}
std::shared_ptr<const ImageAsset> frame(){auto x=std::make_shared<ImageAsset>();x->width=x->height=1;x->rgba={11,22,33,255};return x;}
void runtime(Stage6ShowState& s){
    RdmSnapshot r;r.source.availability=DeviceAvailability::ImportedSnapshot;r.source.provider="Test provider";r.source.observed_unix_seconds=1600000000;r.source.complete=true;assert(s.devices.replace_rdm(std::move(r)).ok);assert(s.devices.rdm().source.has_observation());
    assert(s.sound.configure("Synthetic authorized PCM",48000,1).ok);std::vector<float> pcm(4800,.2f);assert(s.sound.submit_pcm(pcm).ok);assert(s.sound.source_state()==SoundSourceState::Receiving);
    assert(s.agenda_media.frames().configure_provider(1,"Synthetic authorized frame",MediaSourceKind::AuthorizedOutput,1).ok);assert(s.agenda_media.frames().receive(1,{frame(),1,1000}).ok);
}
void stopped(const Stage6ShowState& s){assert(!s.agenda_media.needs_tick()&&s.agenda_media.frames().sources().empty()&&s.devices.rdm().source.availability==DeviceAvailability::Unavailable&&s.sound.source_state()==SoundSourceState::Unavailable&&s.sound.waveform().empty());}
}
int main(){
    Stage6ShowState state;stopped(state);assert(!state.native_source()&&state.local_factory_stopwatch&&state.native_save_error().empty()&&state.channel_pages.pages().empty()&&state.channel_pages.pool_complete());
    std::size_t special=0;for(const auto& f:state.special_masters.families)special+=f.size();assert(special==99);
    PatchTable patch;PatchEntry p{7,2,21,1};p.channel_id=5;assert(patch.set(p));patch.set_type(7,"Dimmer");
    assert(state.channel_pages.store(1).ok&&state.channel_pages.store(2).ok&&state.channel_pages.assign(2,7,5,patch).ok&&state.channel_pages.select(2).ok);
    const auto png_data=png();assert(state.auxiliary.images.import_png(9,"Sparse owned image",png_data).ok&&state.auxiliary.images.set_locked(9,true).ok&&state.auxiliary.images.select(9).ok);
    assert(state.auxiliary.plugins.find(1)&&state.auxiliary.plugins.find(1)->locked&&!state.auxiliary.plugins.find(1)->source&&!state.auxiliary.plugins.erase(1).ok&&!state.auxiliary.plugins.run(1).ok);
    assert(state.auxiliary.plugins.put_local(3,"Inert local script","return 42\n").ok&&state.auxiliary.plugins.select(3).ok&&!state.auxiliary.plugins.run(3).ok);
    const AgendaDefinition d{{2026,12,26},{2026,12,30},3600,AgendaRepeat::Daily,{0,3,101,TimecodeAction::Go,0,0},"Owned"};
    assert(state.agenda_media.agenda().add(d,7).ok&&state.agenda_media.pixel().add_area(2,"Local Area",2.5,1.25).ok);
    PixelOutput o;o.id=4;o.name="Local pixels";o.x=.125;o.w=.5;o.y=.25;o.h=.5;o.columns=9;o.rows=7;assert(state.agenda_media.pixel().add_output(2,o).ok);
    GroupMasterBinding b{{2,1},1,GroupMasterMode::Positive,.7};assert(state.group_masters.restore({{b.address,b}}).ok);
    runtime(state);assert(state.agenda_media.agenda().start({d.first,3599}).ok&&state.agenda_media.needs_tick());
    const auto saved=state.snapshot();std::ostringstream out;std::string error;assert(write_stage6_show(out,saved,error));const auto bytes=out.str();assert(bytes.find("Synthetic authorized")==std::string::npos&&bytes.find("Test provider")==std::string::npos);
    SavedStage6Show decoded;std::istringstream input(bytes);assert(read_stage6_show(input,decoded,error)&&decoded==saved&&decoded.local_factory_stopwatch);
    // Legacy v1 can infer a local factory only from the exact complete local
    // measured special catalogue and no native Timer inventory.
    auto legacy=bytes;legacy.replace(0,legacy.find('\n'),"STAGE6_SHOW 1");SavedStage6Show legacy_read;std::istringstream old(legacy);assert(read_stage6_show(old,legacy_read,error)&&legacy_read.local_factory_stopwatch&&legacy_read==saved);
    assert(state.restore(decoded).ok&&state.snapshot()==saved);stopped(state);assert(state.channel_pages.fixture_at(2,7,patch)==7&&state.group_masters.find(b.address)&&state.group_masters.find(b.address)->level==.7);
    assert(state.auxiliary.images.find(9)->locked&&state.auxiliary.images.find(9)->asset->encoded_png==png_data&&state.auxiliary.images.selected()==9&&!state.auxiliary.images.erase(9).ok);
    std::ostringstream again;assert(write_stage6_show(again,state.snapshot(),error)&&again.str()==bytes);
    // Whole-section parse failure is atomic, cannot consume a next record or
    // replace a previously valid state. Runtime stays live on refused restore.
    auto bad=bytes;bad.replace(bad.find("END_SPECIAL_MASTERS"),19,"BROKEN");std::istringstream corrupt(bad);assert(!read_stage6_show(corrupt,decoded,error)&&decoded==saved);
    runtime(state);auto malformed=saved;malformed.agenda_media.pixel->areas.at(2).outputs.at(4).rows=0;assert(!state.restore(malformed).ok&&state.snapshot()==saved&&state.devices.rdm().source.has_observation());
    bad=bytes;auto end=bad.find("END_STAGE6_SHOW");bad.erase(end);std::istringstream truncated(bad);assert(!read_stage6_show(truncated,decoded,error)&&decoded==saved);
    // Native source guarded independently from selections and runtime data.
    const auto native=direct_channel_page();const auto raw=native.bytes;assert(state.install_native(native,patch).ok&&native.bytes==raw);stopped(state);
    assert(state.native_source()&&!state.local_factory_stopwatch&&state.channel_pages.pool_complete()&&state.channel_pages.find(1)&&!state.channel_pages.find(2)&&!state.channel_pages.fixture_at(1,7,patch));
    assert(!state.auxiliary.images.pool_complete()&&!state.auxiliary.plugins.complete()&&state.special_masters.state==SpecialMasterInventory::State::Missing&&state.group_masters.bindings().empty());
    assert(state.native_save_error().empty()&&state.channel_pages.select(1).ok&&state.native_save_error().empty());
    // Independently invalid duplicate Image roots and unsupported Timer
    // framing must not hide a valid Channel Page pool or invent Stopwatch.
    auto mixed=native;u(mixed.bytes,290);u(mixed.bytes,mixed.bytes.size()+8,8);u(mixed.bytes,290);u(mixed.bytes,mixed.bytes.size()+8,8);
    u(mixed.bytes,296);const auto timer_end=mixed.bytes.size();u(mixed.bytes,0,8);mixed.bytes.resize(mixed.bytes.size()+92);put(mixed.bytes,timer_end,mixed.bytes.size(),8);
    auto installed=state.install_native(mixed,patch);assert(installed.ok&&state.channel_pages.find(1)&&!state.auxiliary.images.pool_complete()&&!state.local_factory_stopwatch&&state.auxiliary.native_timers.state==NativeTimerInventory::State::Unsupported);
    assert(installed.message.find("Images source unavailable")!=std::string::npos&&installed.message.find("Timer source unavailable")!=std::string::npos);
    assert(state.channel_pages.select(1).ok&&state.native_save_error().empty());
    const auto native_saved=state.snapshot();std::ostringstream native_file;assert(write_stage6_show(native_file,native_saved,error));auto native_legacy=native_file.str();native_legacy.replace(0,native_legacy.find('\n'),"STAGE6_SHOW 1");std::istringstream native_old(native_legacy);assert(read_stage6_show(native_old,legacy_read,error)&&!legacy_read.local_factory_stopwatch);
    auto forged=native_file.str();forged.replace(0,forged.find('\n'),"STAGE6_SHOW 2 1");std::istringstream wrong_origin(forged);assert(!read_stage6_show(wrong_origin,legacy_read,error)&&!legacy_read.local_factory_stopwatch);
    runtime(state);assert(state.native_save_error().empty());
    assert(state.channel_pages.label(1,"Edited").ok&&state.native_save_error().find("ChannelPage")!=std::string::npos);
    auto converted=state.snapshot();assert(state.restore(converted).ok&&!state.native_source()&&state.native_save_error().empty());stopped(state);
    state.mark_native_unavailable();assert(state.native_source()&&!state.local_factory_stopwatch&&!state.channel_pages.pool_complete()&&!state.auxiliary.images.pool_complete()&&!state.auxiliary.plugins.complete()&&state.special_masters.state==SpecialMasterInventory::State::Unsupported&&state.native_save_error().empty());
    assert(!state.channel_pages.store(1).ok&&state.agenda_media.pixel().add_area(1).ok&&state.native_save_error().find("Pixel Mapper")!=std::string::npos);
    state.new_show();stopped(state);assert(!state.native_source()&&state.local_factory_stopwatch&&state.native_save_error().empty()&&state.auxiliary.images.objects().empty()&&state.channel_pages.pages().empty()&&state.agenda_media.pixel().areas().empty()&&state.special_masters.state==SpecialMasterInventory::State::Ok);
    std::cout<<"Stage6 aggregate own roundtrip/atomic refusal, immutable native baseline, no provider/clock persistence PASS\n";
}
