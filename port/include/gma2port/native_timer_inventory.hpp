#pragma once
#include "gma2/container.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace gma2port {
struct NativeTimerSettings {
    bool countdown=false,when_restarting_reset=false;
    double countdown_time=0;
    bool operator==(const NativeTimerSettings&)const=default;
};
// Only exact independently framed scalar words around a recognized LP32
// name are retained; this does not interpret opaque native callbacks or
// execute raw source records. Payload variants without known framing are
// represented by slot identity and an unavailable diagnostic.
struct NativeTimerScalars {
    std::uint32_t native_version=0,form_marker=0;
    std::vector<std::uint32_t> before_name; // +24.. validated LP name offset
    std::array<std::uint32_t,9> after_name{};
    bool operator==(const NativeTimerScalars&)const=default;
};
struct NativeTimerObject {
    unsigned slot=0;
    std::string name;
    bool factory_stopwatch=false;
    std::string diagnostic;
    std::optional<NativeTimerSettings> settings;
    std::optional<NativeTimerScalars> scalars;
    [[nodiscard]] bool supported()const{return factory_stopwatch||settings.has_value();}
    bool operator==(const NativeTimerObject&)const=default;
};
struct NativeTimerInventory {
    enum class State { Missing,Unsupported,Corrupt,Ok } state=State::Missing;
    std::map<unsigned,NativeTimerObject> objects;
    std::size_t known=0,unavailable=0;
    std::string diagnostic;
    bool operator==(const NativeTimerInventory&)const=default;
};
[[nodiscard]] NativeTimerInventory decode_native_timer_inventory(const gma2::Container&);
// Revalidate claimed settings against exact scalar evidence (including
// native_version for modern custom), not trusted own-show flags. Local
// authored Timer data belongs in Console's ordinary SavedTimer records.
[[nodiscard]] bool valid_native_timer_object(const NativeTimerObject&);
} // namespace gma2port
