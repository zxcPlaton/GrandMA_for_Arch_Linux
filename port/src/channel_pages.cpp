#include "gma2port/channel_pages.hpp"
#include "gma2port/native_executor_import.hpp"
#include "gma2port/font.hpp"
#include <algorithm>
#include <exception>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>
#include <utility>
namespace gma2port {
namespace {
constexpr std::uint32_t none=0xffffffffu;
constexpr unsigned max_channel=static_cast<unsigned>(std::numeric_limits<int>::max());
bool page_ok(unsigned p){return p>0&&p<=kChannelPageMax;}
bool fader_ok(unsigned f){return f>0&&f<=kChannelFaderCount;}
bool name_ok(const std::string& name){return name.size()<=128&&std::none_of(name.begin(),name.end(),[](unsigned char c){return c<32||c==127;});}
std::string caption(unsigned p){return "Page "+std::to_string(p);}
std::optional<int> logical_fixture(unsigned id,const PatchTable& patch){
    if(!id||id>max_channel)return {};
    const PatchEntry* found=nullptr;
    for(const auto& e:patch.entries())if(e.channel_id==id){if(found)return {};found=&e;}
    if(!found||found->fixture<=0||resolve_dimmer(patch,found->fixture).kind==DimmerKind::Unavailable)return {};
    return found->fixture;
}
// Raw native identity mapping intentionally begins empty until exact class47
// reference and controlled canonical ownership have been independently proven.
// A page/fader assignment remains occupied with its exact raw ref meanwhile.
using NativeBindings=std::map<std::uint32_t,std::pair<int,unsigned>>;
NativeBindings verified_native_bindings(const gma2::Container&,const PatchTable&){return {};}
bool valid_binding(const ChannelFaderBinding& b){
    switch(b.kind){
    case ChannelFaderKind::Empty:return b.native_ref==none&&b.fixture==0&&b.channel_id==0;
    case ChannelFaderKind::NativeUnresolved:return b.native_ref!=none&&b.fixture==0&&b.channel_id==0;
    case ChannelFaderKind::NativeResolved:return b.native_ref!=none&&b.fixture>0&&b.channel_id>0&&b.channel_id<=max_channel;
    case ChannelFaderKind::Local:return b.native_ref==none&&b.fixture>0&&b.channel_id>0&&b.channel_id<=max_channel;
    }
    return false;
}
ChannelPageResult fail(std::string s){return {false,std::move(s)};}
ChannelPageResult success(std::string s){return {true,std::move(s)};}
int first(const ChannelPageWindowState& st,PoolGridLayout g){return std::clamp(st.first_slot,1,std::max(1,static_cast<int>(kChannelPageMax)-std::max(1,g.slot_count())+1));}
void text(Surface& s,Rect r,std::string label,std::uint32_t color,int font=10){
    if(r.w<3||r.h<3)return;
    font=std::min(font,r.h);
    while(!label.empty()&&stroke_text_width(label,font)>r.w){std::size_t n=label.size()-1;while(n&&((static_cast<unsigned char>(label[n])&0xc0)==0x80))--n;label.resize(n);}
    if(!label.empty())s.stroke_text_line(r.x,r.y+(r.h-font)/2,label,color,font);
}
bool end(std::istringstream& s){std::string extra;return !(s>>extra);}
bool row(std::istream& i,std::istringstream& s){std::string b;char c=0;while(i.get(c)){if(c=='\n')break;if(b.size()==4096)return false;b.push_back(c);}if(c!='\n')return false;s.clear();s.str(b);s.imbue(std::locale::classic());return true;}
}
NativeChannelPages decode_native_channel_pages(const gma2::Container& source,const PatchTable& patch){
    using namespace native_executor_detail;
    NativeChannelPages out;
    try{
        const auto roots=gma2::index_show_roots(source);const Record* root=nullptr;
        for(const auto& r:roots)if(r.class_id==103){if(root){out.state=NativeChannelPages::State::Corrupt;out.diagnostic="Duplicate direct native ChannelPage pool";return out;}root=&r;}
        if(!root)return out;
        const auto v=gma2::parse_header(source.bytes);
        if(v.major!=3||v.minor!=9||v.legacy_encoding||!((v.patch==63&&v.build==11)||(v.patch==60&&v.build==38))){out.state=NativeChannelPages::State::Unsupported;out.diagnostic="Unverified native ChannelPage version";return out;}
        Reader rd(source);
        const auto records=rd.children(*root,32,104,kChannelPageMax);
        if(!records){out.state=NativeChannelPages::State::Corrupt;out.diagnostic="Invalid direct native ChannelPage collection";return out;}
        out.declared_pages=records->size();out.pool_complete=true;
        const auto refs=verified_native_bindings(source,patch);
        for(std::size_t i=0;i<records->size();++i){
            const auto& r=(*records)[i];if(!r.class_id)continue;
            ChannelPage page;page.number=static_cast<unsigned>(i+1);page.native=true;page.bindings_known=false;
            const auto name=rd.name(r,32);
            if(name){
                const auto after=36+name->size();
                // Controlled named page and both older independent source
                // inventories proved prefix, exact count, exact zero tail.
                if(rd.is(r,24,0)&&rd.is(r,28,0)&&rd.size(r)==after+132&&rd.is(r,after,30)&&rd.is(r,after+124,0)&&rd.is(r,after+128,0)){
                    page.name=*name;page.bindings_known=true;
                    for(unsigned j=0;j<kChannelFaderCount;++j){
                        const auto raw=rd.field(r,after+4+4*j);if(!raw){page.bindings_known=false;break;}
                        if(*raw==none)continue;
                        auto& b=page.faders[j];b={ChannelFaderKind::NativeUnresolved,*raw,0,0};
                        if(auto it=refs.find(*raw);it!=refs.end())b={ChannelFaderKind::NativeResolved,*raw,it->second.first,it->second.second};
                    }
                }
            }
            if(!page.bindings_known){page.faders={};++out.unavailable_pages;}
            else for(const auto& b:page.faders)if(b.kind!=ChannelFaderKind::Empty){++out.assigned;if(b.kind==ChannelFaderKind::NativeResolved)++out.resolved;else ++out.unresolved;}
            out.pages.emplace(page.number,std::move(page));
        }
        out.state=NativeChannelPages::State::Ok;
        if(out.unavailable_pages||out.unresolved)out.diagnostic="Native ChannelPage identities retained; some fader references unavailable";
        return out;
    }catch(const std::exception&){out={};out.state=NativeChannelPages::State::Corrupt;out.diagnostic="Unreadable native ChannelPage pool";return out;}
}
const ChannelPage* ChannelPageStore::find(unsigned n)const{auto it=pages_.find(n);return it==pages_.end()?nullptr:&it->second;}
void ChannelPageStore::new_show(){pages_.clear();complete_=true;selected_=0;}
ChannelPageResult ChannelPageStore::restore(std::map<unsigned,ChannelPage> pages,bool complete,unsigned selected){
    if(pages.size()>kChannelPageMax||(selected&&!pages.count(selected)))return fail("Invalid ChannelPage selection or count");
    for(const auto& [n,p]:pages){
        if(!page_ok(n)||n!=p.number||!name_ok(p.name)||(!p.native&&!p.bindings_known))return fail("Invalid ChannelPage identity");
        for(const auto& b:p.faders){if(!valid_binding(b)||(!p.bindings_known&&b.kind!=ChannelFaderKind::Empty)||(!p.native&&(b.kind==ChannelFaderKind::NativeResolved||b.kind==ChannelFaderKind::NativeUnresolved)))return fail("Invalid ChannelPage fader binding");}
    }
    pages_=std::move(pages);complete_=complete;selected_=selected;return success("Channel pages restored");
}
ChannelPageResult ChannelPageStore::select(unsigned p){
    const auto* page=find(p);if(!page)return fail(complete_?"Channel page is not stored":"Channel page identity unavailable");
    selected_=p;return success("Channel page "+std::to_string(p)+(page->bindings_known?"":" (fader bindings unavailable)"));
}
ChannelPageResult ChannelPageStore::store(unsigned p){
    if(!page_ok(p)||!complete_)return fail("Channel page number or source unavailable");
    if(find(p))return fail("Channel page already stored");
    const unsigned last=pages_.empty()?0:pages_.rbegin()->first;
    if(p>last+1)return fail("Store the preceding ChannelPage first");
    ChannelPage page;page.number=p;pages_.emplace(p,std::move(page));return success("Stored ChannelPage "+std::to_string(p));
}
ChannelPageResult ChannelPageStore::label(unsigned p,std::string name){
    auto it=pages_.find(p);if(it==pages_.end()||!name_ok(name)||!it->second.bindings_known)return fail("Invalid or unavailable ChannelPage label");
    it->second.name=std::move(name);return success("Label ChannelPage "+std::to_string(p));
}
ChannelPageResult ChannelPageStore::assign(unsigned p,unsigned f,unsigned id,const PatchTable& patch){
    auto it=pages_.find(p);if(it==pages_.end()||!it->second.bindings_known||!fader_ok(f))return fail("ChannelFader destination unavailable");
    const auto key=logical_fixture(id,patch);if(!key)return fail("Logical Channel ID must uniquely resolve a patched dimmer");
    it->second.faders[f-1]={ChannelFaderKind::Local,none,*key,id};return success("Assigned Channel "+std::to_string(id)+" to ChannelFader "+std::to_string(p)+"."+std::to_string(f));
}
ChannelPageResult ChannelPageStore::unassign(unsigned p,unsigned f){
    auto it=pages_.find(p);if(it==pages_.end()||!it->second.bindings_known||!fader_ok(f))return fail("ChannelFader destination unavailable");
    if(it->second.faders[f-1].kind==ChannelFaderKind::Empty)return fail("ChannelFader is empty");
    it->second.faders[f-1]={};return success("ChannelFader unassigned");
}
std::optional<int> ChannelPageStore::fixture_at(unsigned p,unsigned f,const PatchTable& patch)const{
    const auto* page=find(p);if(!page||!page->bindings_known||!fader_ok(f))return {};
    const auto& b=page->faders[f-1];if(b.kind!=ChannelFaderKind::Local&&b.kind!=ChannelFaderKind::NativeResolved)return {};
    const auto resolved=logical_fixture(b.channel_id,patch);if(!resolved||*resolved!=b.fixture)return {};
    return resolved;
}
void render_channel_pages(Surface& s,const Theme& t,Rect body,const ChannelPageStore& store,const ChannelPageWindowState& st,PoolGridShape shape){
    if(body.empty())return;
    s.fill_rect(body.x,body.y,body.w,body.h,t.well);s.frame_rect(body.x,body.y,body.w,body.h,t.frame);
    const auto g=pool_grid_layout(body,shape);const auto h=pool_grid_header(g);
    if(!h.empty()){
        s.fill_rect(h.x,h.y,h.w,h.h,t.panel);s.frame_rect(h.x,h.y,h.w,h.h,t.frame);
        const int d=std::max(1,std::min({10,h.h-2,h.w/3}));
        if(h.h>=8&&h.w>=8)s.disc(static_cast<float>(h.x+2)+static_cast<float>(d)*.5f,static_cast<float>(h.y+2)+static_cast<float>(d)*.5f,static_cast<float>(d)*.45f,t.trackball);
        text(s,{h.x+d+4,h.y+1,std::max(0,h.w-d-5),std::min(h.h-2,14)},store.pool_complete()?"Channel":"Channel ?",t.text,11);
        if(!store.pool_complete()&&h.h>=30)text(s,{h.x+2,h.y+15,h.w-4,h.h-16},"Data unavailable",t.accent_dark,9);
    }
    const int start=first(st,g);
    for(int i=0;i<g.slot_count()&&start+i<=static_cast<int>(kChannelPageMax);++i){
        const auto n=static_cast<unsigned>(start+i);const auto* p=store.find(n);const auto r=pool_grid_rect(g,i);if(r.empty())continue;
        s.fill_rect(r.x,r.y,r.w,r.h,p?t.well:t.background);s.frame_rect(r.x,r.y,r.w,r.h,p?t.text_dim:t.frame);
        const int nh=std::min(12,std::max(0,r.h-2));text(s,{r.x+2,r.y+1,r.w-4,nh},std::to_string(n),p?t.text:t.text_dim);
        if(p){
            if(r.h>=15){const int mid=r.y+r.h/2;s.fill_rect(r.x+1,mid,std::max(0,r.w-2),std::max(0,r.y+r.h-mid-1),t.panel);
                text(s,{r.x+3,mid+1,r.w-6,r.y+r.h-mid-2},p->name.empty()?caption(n):p->name,p->bindings_known?t.text:t.accent_dark,9);}
            const auto count=std::count_if(p->faders.begin(),p->faders.end(),[](const auto& b){return b.kind!=ChannelFaderKind::Empty;});
            const auto unresolved=std::count_if(p->faders.begin(),p->faders.end(),[](const auto& b){return b.kind==ChannelFaderKind::NativeUnresolved;});
            // No invented assignment levels. In generously sized tiles, a
            // local diagnostic for unresolved/unknown source data only.
            if(r.h>=56&&(!p->bindings_known||unresolved))text(s,{r.x+3,r.y+nh+2,r.w-6,r.h/2-nh-3},p->bindings_known?std::to_string(unresolved)+" / "+std::to_string(count)+" ?":"Unavailable",t.accent_dark,9);
            if(store.selected()==n){const int mw=stroke_text_width("C",9);text(s,{r.x+r.w-3-mw,r.y+1,mw,nh},"C",0x00ff00,9);}
        }else if(!store.pool_complete()&&r.h>=24)text(s,{r.x+3,r.y+r.h/2,r.w-6,r.h-r.h/2-2},"?",t.accent_dark,9);
    }
}
ChannelPageWindowAction channel_page_click(ChannelPageStore& store,ChannelPageWindowState& st,Rect body,PoolGridShape shape,int x,int y,int button,PendingVerb verb){
    if(!body.contains(x,y))return {};
    const auto g=pool_grid_layout(body,shape);
    if(button==4||button==5){st.first_slot=std::clamp(first(st,g)+(button==5?1:-1)*std::max(1,g.columns),1,std::max(1,static_cast<int>(kChannelPageMax)-std::max(1,g.slot_count())+1));return {true,true,{}};}
    if(button!=1)return {};
    const auto cell=pool_grid_at(g,x,y);if(cell<0)return {true,true,{}};
    const auto n=static_cast<unsigned>(first(st,g)+cell);if(!page_ok(n))return {true,false,"Channel page out of range"};
    ChannelPageResult result;
    if(verb==PendingVerb::None||verb==PendingVerb::Select)result=store.select(n);
    else if(verb==PendingVerb::Store)result=store.store(n);
    else result=fail("ChannelPage action unavailable; exact source unchanged");
    return {true,result.ok,std::move(result.message)};
}
bool write_channel_pages(std::ostream& out,const ChannelPageStore& store,std::string& error){
    ChannelPageStore checked;const auto valid=checked.restore(store.pages(),store.pool_complete(),store.selected());if(!valid.ok){error=valid.message;return false;}
    std::ostringstream data;data.imbue(std::locale::classic());data<<"CHANNEL_PAGES 1 "<<store.pool_complete()<<' '<<store.selected()<<' '<<store.pages().size()<<'\n';
    for(const auto& [n,p]:store.pages()){
        data<<"channelpage "<<n<<' '<<p.native<<' '<<p.bindings_known<<' '<<std::quoted(p.name)<<'\n';
        for(unsigned j=0;j<kChannelFaderCount;++j){const auto& b=p.faders[j];data<<"channelfader "<<(j+1)<<' '<<static_cast<int>(b.kind)<<' '<<b.native_ref<<' '<<b.fixture<<' '<<b.channel_id<<'\n';}
    }
    data<<"END_CHANNEL_PAGES\n";out<<data.str();if(!out){error="ChannelPage write failed";return false;}return true;
}
bool read_channel_pages(std::istream& in,ChannelPageStore& store,std::string& error){std::istringstream h;if(!row(in,h)){error="Invalid ChannelPage header";return false;}return read_channel_pages_after_header(in,h.str(),store,error);}
bool read_channel_pages_after_header(std::istream& in,const std::string& header,ChannelPageStore& store,std::string& error){
    auto bad=[&](std::string s){error=std::move(s);return false;};std::istringstream s(header);s.imbue(std::locale::classic());std::string tag;int version=0;bool complete=false;unsigned selected=0,n=0;
    if(header.size()>4096||!(s>>tag>>version>>complete>>selected>>n)||tag!="CHANNEL_PAGES"||version!=1||n>kChannelPageMax||!end(s))return bad("Invalid ChannelPage header");
    std::map<unsigned,ChannelPage> pages;
    for(unsigned i=0;i<n;++i){ChannelPage p;if(!row(in,s)||!(s>>tag>>p.number>>p.native>>p.bindings_known>>std::quoted(p.name))||tag!="channelpage"||!end(s)||pages.count(p.number))return bad("Invalid ChannelPage object");
        for(unsigned j=0;j<kChannelFaderCount;++j){unsigned printed=0;int kind=0;auto& b=p.faders[j];if(!row(in,s)||!(s>>tag>>printed>>kind>>b.native_ref>>b.fixture>>b.channel_id)||tag!="channelfader"||printed!=j+1||kind<0||kind>3||!end(s))return bad("Invalid ChannelFader");b.kind=static_cast<ChannelFaderKind>(kind);}
        pages.emplace(p.number,std::move(p));
    }
    if(!row(in,s)||!(s>>tag)||tag!="END_CHANNEL_PAGES"||!end(s))return bad("Truncated ChannelPage section");
    ChannelPageStore candidate;const auto valid=candidate.restore(std::move(pages),complete,selected);if(!valid.ok)return bad(valid.message);store=std::move(candidate);return true;
}
} // namespace gma2port
