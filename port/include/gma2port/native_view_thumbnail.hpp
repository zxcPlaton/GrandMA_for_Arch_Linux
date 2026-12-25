#pragma once
#include "gma2port/ui.hpp"
namespace gma2port {
// Rebuild previews from the independent window renderer and loaded state.
// Serialized vendor bitmaps are never read into this model or copied.
std::size_t rebuild_native_view_thumbnails(SessionState&,const Ui&,const ShowSummary&,const Browser&);
}
