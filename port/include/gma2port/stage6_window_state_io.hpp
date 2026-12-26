#pragma once

#include "gma2port/stage6_window_state.hpp"
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <istream>
#include <locale>
#include <ostream>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>

namespace gma2port {

// Stage6 is a versioned fixed-token suffix to each v9 ViewStore `cell` line.
// Older v1..v8 records do not contain this suffix and restore defaults.
// The outer ViewStore owns bounded line framing, whole-file transaction and
// native raw identity/geometry. This codec deliberately contains only the
// presentation settings, no IDs for a live media/capture provider or device.
namespace stage6_window_io_detail {
inline constexpr std::uint32_t kRecordVersion=3;
inline constexpr std::size_t kMaxRecordBytes=256;
inline constexpr std::size_t kFields=23;
struct Reader {
    std::istream& source;
    std::size_t bytes=0;
    [[nodiscard]] static bool whitespace(int c){return c==' '||c=='\t'||c=='\r'||c=='\n';}
    [[nodiscard]] bool skip(){
        for(;;){const int c=source.peek();if(!whitespace(c))return !source.bad();
            if(bytes>=kMaxRecordBytes)return false;
            source.get();++bytes;}
    }
    [[nodiscard]] bool token(std::string& value){
        value.clear();if(!skip())return false;
        for(;;){
            const int c=source.peek();
            if(c==std::istream::traits_type::eof()||whitespace(c))break;
            if(bytes>=kMaxRecordBytes||value.size()>=16||c==0)return false;
            value.push_back(static_cast<char>(source.get()));++bytes;
        }
        return !value.empty()&&!source.bad();
    }
    [[nodiscard]] bool number(std::uint32_t& value){
        std::string text;if(!token(text)||text.size()>10)return false;
        // Canonical integer grammar. Reject signs, nondecimal and redundant
        // zeroes rather than allowing formatted unsigned extraction to wrap.
        if(text.size()>1&&text.front()=='0')return false;
        for(const char c:text)if(c<'0'||c>'9')return false;
        const auto [end,error]=std::from_chars(text.data(),text.data()+text.size(),value,10);
        return error==std::errc{}&&end==text.data()+text.size();
    }
    [[nodiscard]] bool finished(){return skip()&&source.peek()==std::istream::traits_type::eof()&&source.eof()&&!source.bad();}
};
} // namespace stage6_window_io_detail

// Returns canonical suffix including one leading separator. No mutation of
// the destination stream on invalid settings. The caller commits atomically
// with the entire ViewStore file after all records have passed validation.
[[nodiscard]] inline bool write_stage6_window_options(std::ostream& out,const Stage6PersistentOptions& value){
    using namespace stage6_window_io_detail;
    if(!value.valid())return false;
    std::ostringstream s;s.imbue(std::locale::classic());
    const auto& d=value.rdm.dynamic_sort;
    const auto date=value.agenda_date.value_or(AgendaDate{});
    s<<" s6 "<<kRecordVersion
      <<' '<<static_cast<unsigned>(value.rdm.filter)<<' '<<static_cast<unsigned>(value.rdm.section)<<' '<<static_cast<unsigned>(value.rdm.sort)<<' '<<unsigned(value.rdm.ascending)
      <<' '<<unsigned(d.has_value())<<' '<<(d?static_cast<unsigned>(d->kind):0u)<<' '<<(d?unsigned(d->primary):0u)<<' '<<(d?unsigned(d->subdevice):0u)
      <<' '<<static_cast<unsigned>(value.ndp.view)<<' '<<static_cast<unsigned>(value.ndp.readout)
      <<' '<<static_cast<unsigned>(value.agenda_mode)<<' '<<unsigned(value.agenda_date.has_value())
      <<' '<<(value.agenda_date?date.year:0)<<' '<<(value.agenda_date?date.month:0)<<' '<<(value.agenda_date?date.day:0)<<' '<<unsigned(value.agenda_all)
      <<' '<<value.citp_requested_fps<<' '<<value.pixel_area<<' '<<value.pixel_output<<' '<<unsigned(value.pixel_grid)
      <<' '<<unsigned(value.pixel_areas_outputs)<<' '<<unsigned(value.pixel_move)<<' '<<static_cast<unsigned>(value.master_tab)
      <<' '<<static_cast<unsigned>(value.native_layout.authority)<<' '<<unsigned(value.native_layout.raw_words.has_value());
    if(value.native_layout.raw_words)for(auto word:*value.native_layout.raw_words)s<<' '<<word;
    s<<' '<<unsigned(value.timer_start_stop);
    const auto record=s.str();if(record.size()>kMaxRecordBytes)return false;
    out<<record;return bool(out);
}

// Exactly one suffix, followed by whitespace/end of the caller's bounded
// cell line. A malformed record is transactional: destination remains intact.
[[nodiscard]] inline bool read_stage6_window_options(std::istream& in,Stage6PersistentOptions& value){
    using namespace stage6_window_io_detail;
    Reader reader{in};std::string tag;std::uint32_t version=0;std::array<std::uint32_t,kFields> f{};
    if(!reader.token(tag)||tag!="s6"||!reader.number(version)||(version<1||version>kRecordVersion))return false;
    for(auto& n:f)if(!reader.number(n))return false;
    const auto boolean=[](std::uint32_t n){return n<=1;};
    if(f[0]>4||f[1]>2||f[2]>9||!boolean(f[3])||!boolean(f[4])||f[5]>1||f[6]>65535||f[7]>65535||
       (!f[4]&&(f[5]||f[6]||f[7]))||f[8]>2||f[9]>3||f[10]>3||!boolean(f[11])||
       f[12]>9999||f[13]>12||f[14]>31||(!f[11]&&(f[12]||f[13]||f[14]))||!boolean(f[15])||
       !boolean(f[19])||!boolean(f[20])||!boolean(f[21])||f[22]>3)return false;
    Stage6PersistentOptions candidate;
    candidate.rdm.filter=static_cast<RdmFilter>(f[0]);candidate.rdm.section=static_cast<RdmSection>(f[1]);
    candidate.rdm.sort=static_cast<RdmColumn>(f[2]);candidate.rdm.ascending=f[3]!=0;
    if(f[4])candidate.rdm.dynamic_sort=RdmDynamicColumn{static_cast<RdmDynamicColumn::Kind>(f[5]),static_cast<std::uint16_t>(f[6]),static_cast<std::uint16_t>(f[7])};
    candidate.ndp.view=static_cast<NdpView>(f[8]);candidate.ndp.readout=static_cast<NdpReadout>(f[9]);
    candidate.agenda_mode=static_cast<AgendaMode>(f[10]);
    if(f[11])candidate.agenda_date=AgendaDate{static_cast<int>(f[12]),static_cast<int>(f[13]),static_cast<int>(f[14])};
    candidate.agenda_all=f[15]!=0;candidate.citp_requested_fps=f[16];candidate.pixel_area=f[17];candidate.pixel_output=f[18];
    candidate.pixel_grid=f[19]!=0;candidate.pixel_areas_outputs=f[20]!=0;candidate.pixel_move=f[21]!=0;
    candidate.master_tab=static_cast<MasterWindowTab>(f[22]);
    if(version>=2){
        std::uint32_t authority=0,has_words=0;
        if(!reader.number(authority)||authority>4||!reader.number(has_words)||!boolean(has_words))return false;
        candidate.native_layout.authority=static_cast<NativeLayoutAuthority>(authority);
        if(has_words){std::array<std::uint32_t,9> words{};for(auto& word:words)if(!reader.number(word))return false;
            candidate.native_layout.raw_words=words;}
    }
    if(version>=3){std::uint32_t mode=0;if(!reader.number(mode)||!boolean(mode))return false;candidate.timer_start_stop=mode!=0;}
    if(!reader.finished()||!candidate.valid())return false;
    value=std::move(candidate);return true;
}

} // namespace gma2port
