#include "gma2port/device_windows.hpp"
#include <cassert>
#include <iostream>
#include <limits>
using namespace gma2port;

namespace {
DeviceSource snapshot(bool complete=true){return {DeviceAvailability::ImportedSnapshot,"Synthetic authorized snapshot",{},1735689600,complete};}
void rdm(){
    DeviceSnapshotStore store;RdmWindowState st;RdmSelectionContext ctx;const Rect frame{10,12,1050,390};
    auto click=[&](Rect r,int mouse=1,PendingVerb p=PendingVerb::None){assert(!r.empty());return rdm_window_click(store,st,ctx,frame,r.x+r.w/2,r.y+r.h/2,mouse,p);};
    auto m=rdm_window_model(store.rdm(),st.settings,ctx);assert(m.rows.empty()&&m.notice.find("backend unavailable")!=std::string::npos&&m.notice.find("zero")==std::string::npos);
    assert(!click(rdm_window_layout(frame,st).rows).ok);
    RdmDeviceRecord one;one.uid={0x4242,0x11223344};one.universe=2;one.address=11;one.footprint=4;one.label="Synthetic A";
    one.manufacturer="Synthetic";one.model="Spot";one.fixture_type="Spot A";one.match=RdmMatch::Matched;one.fixture=7;one.channel=22;one.status=DeviceStatus::Warning;
    one.parameters.push_back({0x00f0,0,{"Start Address","",std::uint64_t{11}},true});
    one.parameters.push_back({0x8001,0,{"Vendor payload","",std::vector<std::uint8_t>{0,0xff,0x12}},std::nullopt});
    one.sensors.push_back({3,"Temperature","C",34.2,20.0,41.0,40.5,DeviceStatus::Warning});
    RdmDeviceRecord two;two.uid={0x4242,0x11223345};two.universe=1;two.address=100;two.label="Synthetic B";two.fixture_type="Spot B";two.match=RdmMatch::Unmatched;two.status=DeviceStatus::Normal;
    RdmDeviceRecord three;three.uid={0x4343,0x1234};three.label="Unknown match and universe";
    assert(one.valid()&&two.valid()&&three.valid());
    assert(rdm_uid_text(one.uid)=="4242:11223344");
    assert(device_field_text(one.parameters[1].field)=="Vendor payload: 00FF12");
    assert(!store.replace_rdm({{}, {one}}).ok&&store.revision()==0);
    assert(store.replace_rdm({snapshot(),{one,two,three}}).ok);
    auto rev=store.revision();auto corrupt=one;corrupt.parameters.push_back(one.parameters.front());
    assert(!store.replace_rdm({snapshot(),{corrupt}}).ok&&store.revision()==rev&&store.rdm().records.size()==3);
    corrupt=one;corrupt.address=510;assert(!corrupt.valid());
    corrupt=one;corrupt.sensors[0].present=std::numeric_limits<double>::quiet_NaN();assert(!corrupt.valid());
    corrupt=one;corrupt.label="unsafe\nrecord";assert(!corrupt.valid());
    assert(!store.replace_rdm({snapshot(),{one,one}}).ok&&store.revision()==rev);
    m=rdm_window_model(store.rdm(),st.settings,ctx);assert((m.rows==std::vector<std::size_t>{1,0,2}));
    assert(m.notice.find("not live")!=std::string::npos);
    auto l=rdm_window_layout(frame,st,13);assert(click(l.headers[3],3).ok&&!st.settings.ascending);
    m=rdm_window_model(store.rdm(),st.settings,ctx);assert((m.rows==std::vector<std::size_t>{0,1,2})); // unknown remains last
    assert(click(l.title_buttons[0]).ok&&st.menu==0);l=rdm_window_layout(frame,st);
    assert(click(l.menu_rows[2]).ok&&st.settings.filter==RdmFilter::Selection);
    ctx.selected_fixtures={7};m=rdm_window_model(store.rdm(),st.settings,ctx);
    assert((m.rows==std::vector<std::size_t>{0})&&m.unknown_matches==1&&m.notice.find("unknown filter")!=std::string::npos);
    ctx.selected_fixtures.clear();ctx.selected_channels={22};m=rdm_window_model(store.rdm(),st.settings,ctx);
    assert((m.rows==std::vector<std::size_t>{0})&&m.unknown_matches==1);
    l=rdm_window_layout(frame,st,13);assert(click(l.row_at(0)).ok&&st.selected==one.uid);
    l=rdm_window_layout(frame,st,13);
    assert(!click(l.row_at(0),3).ok&&!click(l.details,1,PendingVerb::Edit).ok&&store.revision()==rev);
    assert(m.dynamic_columns.size()==3);
    st.settings.section=RdmSection::Sensors;m=rdm_window_model(store.rdm(),st.settings,ctx);
    assert(m.dynamic_columns.size()==1&&m.dynamic_columns[0].first.kind==RdmDynamicColumn::Kind::Sensor);
    st.settings.section=RdmSection::ParametersSensors;
    ctx.current_fixture_type="Spot A";st.settings.filter=RdmFilter::CurrentFixtureType;
    m=rdm_window_model(store.rdm(),st.settings,ctx);assert((m.rows==std::vector<std::size_t>{0})&&m.unknown_matches==1);
    st.settings.filter=RdmFilter::AlertsWarnings;m=rdm_window_model(store.rdm(),st.settings,ctx);assert(m.rows.size()==1&&m.rows[0]==0&&m.unknown_matches==1);
    st.settings.filter=RdmFilter::Unmatched;m=rdm_window_model(store.rdm(),st.settings,ctx);assert(m.rows.size()==1&&m.rows[0]==1&&m.unknown_matches==1);
    st.settings.filter=RdmFilter::All;
    l=rdm_window_layout(frame,st,13);assert(l.headers.size()>=11);
    assert(click(l.headers[10],3).ok&&st.settings.dynamic_sort);
    m=rdm_window_model(store.rdm(),st.settings,ctx);assert(m.rows.front()==0);
    Theme theme;
    for(auto r:{frame,Rect{4,5,170,100},Rect{4,5,45,42}}){Surface s(r.x+r.w+5,r.y+r.h+5);s.clear(0x123456);render_rdm_window(s,theme,r,store,st,ctx);for(int y=0;y<s.height();++y)for(int x=0;x<s.width();++x)if(!r.contains(x,y))assert(s.at(x,y)==0x123456);}
    auto live=snapshot();live.availability=DeviceAvailability::Live;
    assert(store.replace_rdm({live,{}}).ok);m=rdm_window_model(store.rdm(),st.settings,ctx);assert(m.notice.find("no matching observed responders")!=std::string::npos);
    DeviceSource disconnected;disconnected.availability=DeviceAvailability::Disconnected;disconnected.provider="Synthetic provider";
    assert(store.replace_rdm({disconnected,{}}).ok);m=rdm_window_model(store.rdm(),st.settings,ctx);assert(m.notice.find("disconnected")!=std::string::npos&&m.notice.find("no matching observed") == std::string::npos);
    std::cout<<"ok: real typed RDM identity/parameter/sensors, validated provider snapshots, exact filters and sort, missing facts/source and no remote action\n";
}
void ndp(){
    DeviceSnapshotStore store;NdpWindowState st;const Rect frame{10,12,800,400};
    auto click=[&](Rect r,int mouse=1,PendingVerb p=PendingVerb::None){assert(!r.empty());return ndp_window_click(store,st,frame,r.x+r.w/2,r.y+r.h/2,mouse,p);};
    auto m=ndp_window_model(store.ndp(),st);assert(m.children.empty()&&m.notice.find("backend unavailable")!=std::string::npos);
    auto l=ndp_window_layout(frame,st);assert(!click(l.title_buttons[1]).ok&&!click(l.rows).ok);
    NdpRecord rack;rack.path={2,0,0,0};rack.name="Synthetic rack";rack.status=DeviceStatus::Warning;
    rack.properties.push_back({"Master NDP","",std::string("Synthetic controller")});
    rack.consumption.push_back({"Voltage","V",230.4});rack.errors={"Synthetic warning"};
    NdpRecord crate;crate.path={2,1,0,0};crate.name="crate";NdpRecord module;module.path={2,1,2,0};module.name="module";
    NdpRecord dimmer;dimmer.path={2,1,2,3};dimmer.name="Observed dimmer 3";dimmer.status=DeviceStatus::Alert;
    dimmer.channel_configuration.push_back({"Patch1","",std::uint64_t{51}});dimmer.consumption.push_back({"Current","A",1.25});
    dimmer.errors={"Observed fault"};
    assert(ndp_path_text(dimmer.path)=="2:1:2:3"&&dimmer.path.parent()==module.path);
    assert(!store.replace_ndp({snapshot(),{rack,dimmer},{}}).ok);
    NdpLogRecord log{dimmer.path,1735689700,DeviceStatus::Alert,"Observed fault"};
    NdpLogRecord sibling{rack.path,1735689600,DeviceStatus::Warning,"Observed rack warning"};
    assert(store.replace_ndp({snapshot(false),{dimmer,crate,rack,module},{log,sibling}}).ok);
    const auto rev=store.revision();m=ndp_window_model(store.ndp(),st);
    assert(m.children.size()==1&&store.ndp().records[m.children[0]].path==rack.path);
    assert(m.details.size()==1&&m.logs.size()==2&&m.logs[0]==1&&m.logs[1]==0);
    for(auto want:{rack.path,crate.path,module.path,dimmer.path}){
      l=ndp_window_layout(frame,st);assert(click(l.row_at(0)).ok&&st.location==want);
      m=ndp_window_model(store.ndp(),st);assert(m.location==want);
    }
    assert(m.children.empty()&&m.logs==std::vector<std::size_t>{0});
    l=ndp_window_layout(frame,st);assert(click(l.title_buttons[0]).ok&&st.settings.view==NdpView::Dimmer);
    assert(click(l.title_buttons[0]).ok&&st.settings.view==NdpView::Log);
    assert(click(l.title_buttons[2]).ok&&st.settings.readout==NdpReadout::Error);
    assert(click(l.title_buttons[2]).ok&&st.settings.readout==NdpReadout::Property);
    assert(click(l.title_buttons[2]).ok&&st.settings.readout==NdpReadout::Consumption);
    assert(!click(l.title_buttons[1]).ok&&store.revision()==rev);
    assert(!click(l.details,3).ok&&!click(l.details,1,PendingVerb::Edit).ok&&store.revision()==rev);
    assert(click(l.title_buttons[3]).ok&&st.location==module.path);
    // Sparse actual hierarchy never creates dimmer 1 or 2 from a dimmer count.
    m=ndp_window_model(store.ndp(),st);assert(m.children.size()==1&&store.ndp().records[m.children.front()].path==dimmer.path);
    Theme theme;for(auto mode:{NdpView::Normal,NdpView::Dimmer,NdpView::Log}){st.settings.view=mode;for(auto r:{frame,Rect{4,5,170,100},Rect{4,5,45,42}}){Surface s(r.x+r.w+5,r.y+r.h+5);s.clear(0x123456);render_ndp_window(s,theme,r,store,st);for(int y=0;y<s.height();++y)for(int x=0;x<s.width();++x)if(!r.contains(x,y))assert(s.at(x,y)==0x123456);}}
    assert(!store.replace_ndp({snapshot(),{rack,crate,module,dimmer,dimmer},{}}).ok&&store.revision()==rev);
    assert(store.replace_ndp({snapshot(),{rack},{}}).ok);m=ndp_window_model(store.ndp(),st);assert(m.location==rack.path&&m.children.empty()&&m.logs.empty());
    std::cout<<"ok: actual sparse MA NDP hierarchy, local normal/dimmer/log and readout modes, observed measurements/errors only, all action writes refused\n";
}
}
int main(){rdm();ndp();std::cout<<"all RDM and MA NDP device window tests passed\n";}
