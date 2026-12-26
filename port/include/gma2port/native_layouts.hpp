#pragma once

#include "gma2/container.hpp"
#include "gma2port/layout_window.hpp"
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace gma2port {

// Only positively recovered geometry is drawn. This evidence preserves the
// source location and numeric identity of refused objects, separate from the
// LayoutStore's editable local model; no opaque vendor payload is copied.
struct NativeLayoutUnknown {
    int slot=0;
    std::size_t element_index=0; // 1-based when verified, 0=unverified whole section
    std::uint32_t native_class=0;
    std::size_t source_offset=0;
    std::uint32_t subfixture_ref=0;
    bool geometry_known=false;
    std::string reason;
};
struct NativeLayouts {
    std::map<int,LayoutObject> objects;
    bool pool_complete=false;
    std::vector<std::string> diagnostics;
    std::vector<NativeLayoutUnknown> unknown;
    std::size_t resolved_elements=0,unresolved_elements=0,unavailable_layouts=0;
};

// Measured original 3.9.63.11 root299 -> pool235 -> positional Group75
// -> LayoutData236 with inline 76-byte fixture geometry and style child
// block289. Other object/shape variants and style fields remain unknown.
// A fixture reference is selectable only after exact single-subfixture
// ownership and the same canonical source allocation block used by Console
// have been proven. The supplied PatchTable must be freshly loaded from this
// same source, not a previous show's patch or an arbitrary fixture mapping.
// Native class47 raw allocation does not establish an original physical
// DMX patch; this decoder only joins the existing port's internal keys.
[[nodiscard]] NativeLayouts decode_native_layouts(const gma2::Container& source,const PatchTable& patch);

} // namespace gma2port
