#pragma once
#include "gma2port/timecode_store.hpp"
#include <iosfwd>
namespace gma2port {
// Counted own-show section. Only definitions and selections persist; all
// running clock, record/play state and dispatcher state restore STOPPED.
[[nodiscard]] bool write_timecode_store(std::ostream&,const TimecodeStore&,std::string& error);
[[nodiscard]] bool read_timecode_store(std::istream&,TimecodeStore&,std::string& error);
[[nodiscard]] bool read_timecode_store_after_header(std::istream&,const std::string& header,TimecodeStore&,std::string& error);
}
