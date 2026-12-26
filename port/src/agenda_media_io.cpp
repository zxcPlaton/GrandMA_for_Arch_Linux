#include "gma2port/agenda_media_io.hpp"
#include <locale>
#include <sstream>
#include <utility>

namespace gma2port {
AgendaMediaRecordStatus AgendaMediaRecords::read(std::string_view line,std::string& error){
    if(line.starts_with("agenda-media-meta")){
        if(line.size()>128||meta_seen_){error="Duplicate or oversized Agenda media metadata";return AgendaMediaRecordStatus::Rejected;}
        std::istringstream input{std::string(line)};input.imbue(std::locale::classic());
        std::string tag;int version=0,unknown=0;
        if(!(input>>tag>>version>>unknown)||tag!="agenda-media-meta"||version!=1||(unknown!=0&&unknown!=1)){
            error="Invalid Agenda media metadata";return AgendaMediaRecordStatus::Rejected;
        }
        input>>std::ws;if(!input.eof()||input.bad()){error="Extra Agenda media metadata";return AgendaMediaRecordStatus::Rejected;}
        meta_seen_=true;seen=true;data.native_pixel_mapping_unknown=unknown!=0;return AgendaMediaRecordStatus::Accepted;
    }
    const auto a=agenda_.read(line,error);
    if(a==AgendaRecordStatus::Rejected)return AgendaMediaRecordStatus::Rejected;
    if(a==AgendaRecordStatus::Accepted){seen=true;return AgendaMediaRecordStatus::Accepted;}
    const auto p=pixel_.read(line,error);
    if(p==PixelRecordStatus::Rejected)return AgendaMediaRecordStatus::Rejected;
    if(p==PixelRecordStatus::Accepted){seen=true;return AgendaMediaRecordStatus::Accepted;}
    return AgendaMediaRecordStatus::NotMine;
}
bool AgendaMediaRecords::finish(std::string& error){
    if(!agenda_.finish(error)||!pixel_.finish(error))return false;
    if(seen&&(!meta_seen_||!agenda_.seen||!pixel_.seen)){error="Incomplete Agenda/media preview section";return false;}
    if(agenda_.seen)data.agenda=agenda_.data;
    if(pixel_.seen)data.pixel=pixel_.data;
    error.clear();return true;
}
bool write_agenda_media_records(std::ostream& out,const SavedAgendaMedia& saved,std::string& error){
    // Validate the entire section before writing any bytes to the caller.
    std::ostringstream bytes;bytes.imbue(std::locale::classic());
    if(!saved.agenda&&!saved.pixel&&!saved.native_pixel_mapping_unknown){error.clear();return true;} // legacy absent
    if(!saved.agenda||!saved.pixel){error="Incomplete Agenda/media preview state";return false;}
    bytes<<"agenda-media-meta 1 "<<int(saved.native_pixel_mapping_unknown)<<'\n';
    if(!write_agenda_records(bytes,*saved.agenda,error)||!write_pixel_preview_records(bytes,*saved.pixel,error))return false;
    out<<bytes.str();if(!out){error="Writing Agenda/media preview failed";return false;}error.clear();return true;
}

SavedAgendaMedia AgendaMediaState::snapshot()const{
    return {SavedAgenda{agenda_.objects(),agenda_.complete()},SavedPixelPreview{pixel_.areas()},native_pixel_mapping_unknown_};
}
MediaPreviewResult AgendaMediaState::restore(const SavedAgendaMedia& saved){
    if(bool(saved.agenda)!=bool(saved.pixel)||(!saved.agenda&&saved.native_pixel_mapping_unknown))
        return {false,"Incomplete Agenda/media preview state"};
    AgendaStore staged_agenda;PixelMapperStore staged_pixel;
    const auto a=saved.agenda?staged_agenda.replace(saved.agenda->objects,saved.agenda->complete):staged_agenda.replace({},true);
    if(!a.ok)return {false,a.message};
    const auto p=saved.pixel?staged_pixel.replace(saved.pixel->areas):staged_pixel.replace({});
    if(!p.ok)return p;
    // Scope all active providers/frames to the previous running show. The
    // production UI also resets transient per-window source/held state.
    agenda_=std::move(staged_agenda);pixel_=std::move(staged_pixel);frames_.clear();
    native_pixel_mapping_unknown_=saved.native_pixel_mapping_unknown;native_baseline_.reset();
    return {true,"Agenda stopped; local preview geometry restored; frame providers disconnected"};
}
MediaPreviewResult AgendaMediaState::install_native(const gma2::Container& source){
    auto decoded=decode_native_agenda(source);
    SavedAgendaMedia saved{SavedAgenda{std::move(decoded.objects),decoded.complete},SavedPixelPreview{},true};
    const auto result=restore(saved);
    if(!result.ok){mark_native_unavailable();return result;}
    native_baseline_=snapshot();
    return {true,(decoded.diagnostic.empty()?std::string{}:decoded.diagnostic+"; ")+"Native VPU mapping unverified: local preview initially empty"};
}
void AgendaMediaState::mark_native_unavailable(){
    (void)restore({SavedAgenda{{},false},SavedPixelPreview{},true});native_baseline_=snapshot();
}
void AgendaMediaState::new_show(){(void)restore({});}
std::string AgendaMediaState::native_save_error()const{
    if(!native_baseline_)return {};
    const auto current=snapshot();
    if(current.agenda!=native_baseline_->agenda)return "Native Agenda changes cannot be written; save an independent show";
    if(current.pixel!=native_baseline_->pixel)return "Local Pixel Mapper preview geometry cannot be written to a native show; save an independent show";
    return {};
}
void AgendaMediaState::observe(AgendaClock now,const AgendaStore::Dispatch& dispatch){agenda_.observe(now,dispatch);}
AgendaResult AgendaMediaState::test(unsigned slot,const AgendaStore::Dispatch& dispatch)const{
    const auto event=agenda_.test(slot);
    if(!event)return {false,"No executable locally authored Agenda appointment"};
    if(!dispatch)return {false,"No structured Agenda dispatcher"};
    const auto result=dispatch(*event);return {result.ok,result.message};
}
} // namespace gma2port
