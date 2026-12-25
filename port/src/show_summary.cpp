#include "gma2port/show_summary.hpp"
#include "gma2port/native_channel_attributes.hpp"
#include "gma2port/native_stage_positions.hpp"
#include "gma2port/show_save.hpp"
#include "gma2port/console.hpp"
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include "gma2port/presets.hpp"
#include "gma2/cue.hpp"
#include "gma2/show_file.hpp"
#include "gma2/tree.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <utility>

namespace gma2port {

namespace {

// DB_FIXTURE_TYPE: the show's own fixture-type table. Declared here because load_summary reads it
// and the other class constants sit in a later anonymous namespace -- using one above its
// definition was a compile error, the same shape of mistake the attribute table made before.
constexpr std::uint32_t kFixtureTypeClass = 35;

// Reads a little-endian 32-bit word. Declared before load_summary because the
// attribute table is read there: it used to sit further down, and using it above
// its definition was a compile error rather than something to work around.
std::uint32_t word_at(const std::vector<std::byte>& bytes, std::size_t pos) {
  std::uint32_t v = 0;
  for (int i = 0; i < 4; ++i)
    v |= static_cast<std::uint32_t>(
             static_cast<unsigned char>(bytes[pos + static_cast<std::size_t>(i)]))
         << (8 * i);
  return v;
}

} // namespace

// DB_EFFECT_POOL_COLLECT (79) -> DB_EFFECT_POOL (80) -> DB_EFFECT (81), the chain the desk's own
// effect pool is built from.
//
// This exists because the generic tree walk cannot answer this question. `decode_children` accepts a
// candidate child block only when it ends exactly at the parent's end, and among survivors it prefers
// the LARGEST known-id block. For class 79 BOTH the true block (one class-80 pool) and a collapsed one
// (every class-81 record, pool included) satisfy that test: the pool record's payload opens with its
// child count, so the flat interpretation starts four bytes later and still lands on the same
// endpoint. The tree is right to accept it under its own rule; the effect pool needs the NESTED
// answer, so the chain is read here instead of inferred from a walk.
//
// Measured on five shows (for_my_deepseek, surpriz, surpriz (summer school), theatre al 22-10-2025,
// difficult memories): the chain is always 79 -> exactly one 80 -> N slots. The slot numbers are then
// the desk's: 1-based positions in that array, which is why slots 1 and 15 land empty and slots
// 4/12/27 carry the names the desk shows (Dimmer Sin / RGB Chase / P/T Circle) -- the three points the
// same-show A/B test measured. Reading class-81 records from the whole show put those names at
// 1/26/12, the discrepancy this replaces.
namespace {

struct EffectChild {
  std::uint32_t class_id = 0;
  std::size_t header_offset = 0;
  std::size_t payload_offset = 0;
  std::size_t end_offset = 0;
};

// Endpoint width follows the CONTAINER's version, not a constant: 3.9.x stores 8-byte endpoints and
// the older format stores 4. Reading a legacy show with the wide reader finds no child block at all
// (mean girls answered "effects=0" until this was passed through), which is the honest failure of a
// wrong width rather than a wrong pool.
bool endpoint_is_wide(const gma2::Container& container) {
  const auto v = gma2::parse_header(container.bytes);
  const std::uint32_t packed = (static_cast<std::uint32_t>(v.major) << 24U) |
                               (static_cast<std::uint32_t>(v.minor) << 16U) |
                               (static_cast<std::uint32_t>(v.patch) << 8U) | v.build;
  return packed >= 0x02075300U;
}

// Parses a child block that must consume `end` exactly. Mirrors the reader in gma2/tree.cpp; kept
// separate because the effect pool needs the EARLIEST correct block, not the largest one.
bool parse_effect_child_block(const std::vector<std::byte>& bytes, std::size_t start,
                              std::size_t end, bool wide, std::vector<EffectChild>& out) {
  out.clear();
  if (start + 4 > end || end > bytes.size())
    return false;
  const std::uint32_t count = word_at(bytes, start);
  if (count == 0 || count > 4096)
    return false;
  const std::size_t header = wide ? 12U : 8U;
  if (static_cast<std::size_t>(count) * 4 > end - start)
    return false;
  std::size_t pos = start + 4;
  std::size_t last_end = 0;
  for (std::uint32_t i = 0; i < count; ++i) {
    if (pos + 4 > end)
      return false;
    const std::uint32_t id = word_at(bytes, pos);
    if (id == 0) {
      // A null slot occupies four bytes and has no endpoint.
      out.push_back(EffectChild{0, pos, pos + 4, pos + 4});
      pos += 4;
      continue;
    }
    if (pos + header > end)
      return false;
    const std::uint64_t endpoint =
        wide ? (static_cast<std::uint64_t>(word_at(bytes, pos + 4)) |
                (static_cast<std::uint64_t>(word_at(bytes, pos + 8)) << 32))
             : static_cast<std::uint64_t>(word_at(bytes, pos + 4));
    const std::size_t payload = pos + header;
    if (endpoint < payload || endpoint > end || endpoint < last_end)
      return false;
    out.push_back(EffectChild{id, pos, payload, static_cast<std::size_t>(endpoint)});
    last_end = static_cast<std::size_t>(endpoint);
    pos = last_end;
  }
  return pos == end;
}

// The nested reading of one parent: the FIRST start whose block ends exactly at the parent's end.
// Checked over a whole show: of 917 parents with children, this rule and the largest-block rule
// disagree on 43, and every disagreement is a parent whose payload embeds a nested pool/collect
// record (classes 78, 62, 196, 87, 27, 320, 18 and 79). For class 79 the earliest block is the true
// 80 record; the largest one is the collapsed flat list.
bool decode_effect_children(const std::vector<std::byte>& bytes, const EffectChild& parent,
                            bool wide, std::vector<EffectChild>& out) {
  for (std::size_t start = parent.payload_offset; start + 4 <= parent.end_offset; ++start)
    if (parse_effect_child_block(bytes, start, parent.end_offset, wide, out))
      return true;
  return false;
}

} // namespace

std::vector<PoolItem> decode_effect_pool(const gma2::Container& container,
                                         const std::vector<gma2::TreeNode>& roots) {
  std::vector<PoolItem> items;
  for (const auto& root : roots) {
    if (root.record.class_id != 79)
      continue;
    const EffectChild collect{79, root.record.header_offset, root.record.payload_offset,
                              root.record.end_offset};
    const bool wide = endpoint_is_wide(container);
    std::vector<EffectChild> pool_level;
    if (!decode_effect_children(container.bytes, collect, wide, pool_level))
      return items;
    // Exactly one class-80 record, the pool itself. A show whose 79 carries another shape is left
    // undecoded rather than approximated: an unknown shape must not invent slot numbers.
    if(pool_level.size()!=1||pool_level.front().class_id!=80)return items;
    const EffectChild* pool=&pool_level.front();
    std::vector<EffectChild> slots;
    if (!decode_effect_children(container.bytes, *pool, wide, slots))
      return items;
    if(std::any_of(slots.begin(),slots.end(),[](const auto& s){return s.class_id!=0&&s.class_id!=81;}))return items;
    items.reserve(slots.size());
    for (std::size_t i = 0; i < slots.size(); ++i) {
      const auto& slot = slots[i];
      // An EMPTY slot keeps its number. Dropping it would renumber every effect after it and point
      // the operator at the wrong object -- which is exactly why the desk shows 1 and 15 blank and
      // still calls the next one 16.
      std::string name;
      if (slot.class_id == 81) {
        const gma2::RootRecord rr{slot.class_id, slot.header_offset, slot.payload_offset,
                                 slot.end_offset};
        if (const auto nm = gma2::read_object_name(container, rr))
          name = *nm;
        if(name.empty())name="(unreadable effect name)";
      }
      items.push_back(PoolItem{std::to_string(i + 1), name, false});
    }
    return items;
  }
  return items;
}

std::vector<PoolItem> decode_macro_pool(const gma2::Container& container,
                                        const std::vector<gma2::TreeNode>& roots) {
  std::vector<PoolItem> items;
  for (const auto& root : roots) {
    if (root.record.class_id != 87)
      continue;
    // Direct class-89 children are the macro slots; a class-0 child is a genuinely empty slot and
    // keeps its number. A class-88 pool (mean girls) carries its own children in a different shape,
    // and that shape has not been measured: when the only children are class-88, return the pool's
    // direct children read by position only if they are class 89, otherwise leave the list empty
    // so the pool says it could not be numbered instead of inventing numbers.
    std::vector<const gma2::TreeNode*> slots;
    std::function<void(const gma2::TreeNode&)> gather = [&](const gma2::TreeNode& n) {
      if (n.record.class_id == 88) {
        for (const auto& c : n.children)
          slots.push_back(&c);
        return;
      }
      slots.push_back(&n);
    };
    for (const auto& child : root.children)
      gather(child);
    if (slots.empty())
      return items;
    items.reserve(slots.size());
    for (std::size_t i = 0; i < slots.size(); ++i) {
      const auto* slot = slots[i];
      std::string name;
      if (slot->record.class_id == 89) {
        if (const auto nm = gma2::read_object_name(container, slot->record))
          name = *nm;
      }
      items.push_back(PoolItem{std::to_string(i + 1), name, false});
    }
    return items;
  }
  return items;
}

std::vector<int> decode_group_members(const std::vector<std::byte>& bytes,
                                      std::size_t payload_offset, std::size_t end_offset,
                                      const std::string& name) {
  std::vector<int> ids;
  if (name.empty())
    return ids;
  const std::size_t beg = payload_offset;
  const std::size_t end = std::min(end_offset, bytes.size());
  if (beg >= end)
    return ids;
  // The name is not at a fixed offset from the payload start: an earlier attempt assumed +52 and read
  // count = 2236742400 for group "All". Locate the text instead.
  std::size_t at = std::string::npos;
  for (std::size_t p = beg; p + name.size() <= end; ++p) {
    if (std::memcmp(bytes.data() + p, name.data(), name.size()) == 0) {
      at = p;
      break;
    }
  }
  if (at == std::string::npos)
    return ids;
  const std::size_t cp = at + name.size();
  if (cp + 4 > end)
    return ids;
  const std::uint32_t count = word_at(bytes, cp);
  if (count == 0 || count >= 2000 || cp + 4 + static_cast<std::size_t>(count) * 4 > end)
    return ids;
  for (std::uint32_t i = 0; i < count; ++i) {
    const std::uint32_t v = word_at(bytes, cp + 4 + static_cast<std::size_t>(i) * 4);
    if (v == 0 || v > 100000) {
      ids.clear();
      return ids;
    }
    ids.push_back(static_cast<int>(v));
  }
  return ids;
}

// A distinct decoder: the effect-pool heuristic is not suitable for a mostly-null
// group pool. The measured 3.9.60/3.9.63 framing is positional and exact at each endpoint.
bool decode_native_group_pool(const gma2::Container& c, ShowSummary& out) {
  out.groups.clear(); out.group_subfixture_ids.clear();
  if(c.version.major!=3||c.version.minor!=9||(c.version.patch!=60&&c.version.patch!=63)) return false;
  const auto& b=c.bytes;
  const auto children=[&](const gma2::RootRecord& p,std::size_t offset,std::uint32_t max,
                          std::uint32_t expected,std::vector<gma2::RootRecord>& result){
    if(p.payload_offset>p.end_offset||p.end_offset>b.size()||offset+4>p.end_offset-p.payload_offset)return false;
    auto pos=p.payload_offset+offset;const auto count=word_at(b,pos);pos+=4;
    if(count>max||count>(p.end_offset-pos)/4)return false;
    for(std::uint32_t i=0;i<count;++i){
      if(p.end_offset-pos<4)return false;
      const auto hdr=pos;const auto kind=word_at(b,pos);pos+=4;
      if(kind==0){result.push_back({0,hdr,pos,pos});continue;}
      if(kind!=expected||p.end_offset-pos<8||word_at(b,pos+4)!=0)return false;
      const auto end=static_cast<std::size_t>(word_at(b,pos));pos+=8;
      if(end<pos||end>p.end_offset)return false;
      result.push_back({kind,hdr,pos,end});pos=end;
    }return pos==p.end_offset;
  };
  const auto roots=gma2::index_show_roots(c);const gma2::RootRecord* collect=nullptr;
  for(const auto& r:roots)if(r.class_id==73){if(collect)return false;collect=&r;}
  if(!collect)return true; // absent group pool, not an error
  std::vector<gma2::RootRecord> pools,slots;
  if(!children(*collect,24,1,74,pools)||pools.size()!=1||pools.front().class_id!=74||
     !children(pools.front(),32,9999,75,slots))return false;
  std::size_t malformed=0;
  for(std::size_t index=0;index<slots.size();++index){
    const auto& g=slots[index];if(g.class_id==0)continue;
    const auto beg=g.payload_offset,end=g.end_offset;
    // LP32 name at +48, member count immediately thereafter, then exact 12-byte tail.
    if(end-beg<68){++malformed;continue;}
    const auto n=word_at(b,beg+48);if(n>512||n>end-beg-68){++malformed;continue;}
    std::string name;name.reserve(n);bool valid=true;
    for(std::size_t k=0;k<n;++k){const auto ch=std::to_integer<unsigned char>(b[beg+52+k]);if(ch<32||ch==127){valid=false;break;}name.push_back(static_cast<char>(ch));}
    const auto m=beg+52+n;const auto count=word_at(b,m);
    if(!valid||count>99999||end-m-16!=static_cast<std::size_t>(count)*4){++malformed;continue;}
    std::vector<std::uint32_t> members;members.reserve(count);
    for(std::size_t k=0;k<count;++k){const auto id=word_at(b,m+4+k*4);if(!id){valid=false;break;}members.push_back(id);}
    if(!valid){++malformed;continue;}
    const int slot=static_cast<int>(index+1);out.groups.push_back({std::to_string(slot),name,false});
    out.group_subfixture_ids.emplace(slot,std::move(members));
  }
  if(malformed)std::fprintf(stderr,"native groups: refused %zu malformed group record(s)\n",malformed);
  return true;
}

ShowSummary load_summary(const std::string& path) {
  const auto show = gma2::open_show(path);
  ShowSummary out;
  out.file = path;
  out.version = show.version.text();
  out.objects = show.objects.size();

  for (const auto& o : show.objects) {
    out.text_fields += o.strings.size();
    if (o.class_id == 4 && out.show_name.empty()) {
      // DB_GLOBAL_SETTINGS: the show name is the field that is not a path.
      for (const auto& s : o.strings) {
        if (s.text.find('/') == std::string::npos && s.text.size() > 1)
          out.show_name = s.text;
      }
    }
    if (o.class_id == 17) {
      for (const auto& s : o.strings) {
        if (s.text.size() >= 2 && s.text.find('/') == std::string::npos)
          out.stations.push_back(PoolItem{"", s.text, false});
      }
    }
  }

  // Object tree: children of collections are real objects (sequences, cues).
  const auto container = gma2::read_container(path);
  const auto roots = gma2::build_tree(container);
  const auto st = gma2::stats_of(roots);
  out.tree_nodes = st.nodes;
  out.tree_depth = st.max_depth;

  // Sequences with their own cues, in show order. The hierarchy is used rather
  // than two flat lists, so a cue is shown under the sequence it belongs to.
  const auto sequences = gma2::read_sequences_from(container, roots);
  for (const auto& seq : sequences) {
    out.sequences.push_back(PoolItem{
        std::to_string(seq.position),
        seq.name ? *seq.name : std::string("SEQUENCE " + std::to_string(seq.position)), false});
    for (const auto& cue : seq.cues) {
      out.cues.push_back(PoolItem{
          std::to_string(seq.position) + "." + std::to_string(cue.position),
          cue.name ? *cue.name : std::string("CUE " + std::to_string(cue.position)), false});
      // Real decoded timing, in the same order as `cues`. A cue whose timing was NOT recovered
      // leaves every optional empty, and the sheet then draws a blank cell instead of 0.0.
      out.cue_timings.push_back(cue.timing);
      // The owning sequence, index-matched with `cues`. Derived from the SAME hierarchy walk, so it
      // cannot drift from the "seq.cue" number built above.
      out.cue_sequences.push_back(seq.position);
    }
  }
  out.hierarchy = sequences;
  // Levels and positions, resolved to DMX addresses. A show whose cue bodies could not
  // be decoded simply yields an empty map; nothing downstream invents values.
  // Levels and positions, resolved through the channel table. A show whose cue bodies
  // could not be decoded simply yields an empty map; nothing downstream invents values.
  {
    const auto decoded = gma2::decode_cue_levels(container, roots);
    out.levels = decoded.sequences;
    out.levels_reliable = decoded.address_map_reliable;
    out.untrusted_cues = decoded.untrusted_cues;
  }

  // Real pool contents. Classes 45 (presets) and 57 (fixtures) carry readable
  // names in this show, so the pools show actual objects instead of placeholders.
  // Deduplicated: a name can repeat across records, and a pool listing the same
  // label five times would misrepresent the show.
  const auto collect_names = [&](std::uint32_t class_id, bool deduplicate = true) {
    std::vector<PoolItem> items;
    std::set<std::string> seen;
    std::vector<const gma2::TreeNode*> stack;
    for (const auto& r : roots)
      stack.push_back(&r);
    while (!stack.empty()) {
      const auto* n = stack.back();
      stack.pop_back();
      if (n->record.class_id == class_id) {
        const auto nm = gma2::read_object_name(container, n->record);
        if (nm && !nm->empty() && (!deduplicate || seen.insert(*nm).second))
          // The record carries a NAME but no object number, so the number is the object's POSITION in
          // the show's own pool order -- derived from the file, not hardcoded. An empty number made a
          // pool click answer "Preset " with nothing after it, which is how this was found.
          items.push_back(
              PoolItem{std::to_string(items.size() + 1), *nm, false});
      }
      for (const auto& ch : n->children)
        stack.push_back(&ch);
    }
    return items;
  };
  // A CORRECTION, measured, not a preference. These two lines used to read
  //   out.presets  = collect_names(45);
  //   out.fixtures = collect_names(57);
  // and BOTH were wrong, in opposite directions.
  //
  // Class 45 is the FIXTURE class, not the preset class. Measured three ways on two shows:
  //   - class 46 is a subfixture, and a subfixture is where the DMX address lives; only class 45
  //     records own class-46 children (43/76 in theatre_demo_show, 112/174 in mean girls);
  //   - the patch decoder, which walks class 45 looking for subfixture addresses, returns 33 real
  //     fixtures with addresses 1/10/16/41... and footprints 7/5/25 -- a preset has no address;
  //   - splitting class 45 by "owns a subfixture" separates a fixture reading (addresses 62..69,
  //     label 'Hazer') from a plain fixture label ('Acting Area', 'WALL COLOR 2 R'). Same class either
  //     way; there is no second class hiding in it.
  // So the Preset pool was drawing the names of LIGHTING FIXTURES under a preset heading.
  //
  // Class 57 is the 3D scene-object class ("Stage Plane 1", "Curtain 2 10"), not fixtures either.
  //
  // The real preset class was not found: probing every class for preset-shaped names ("1.1", "2.3")
  // matched only image and show-history records. Naming nothing beats naming the wrong thing, so the
  // PRESET pool now refuses instead of listing fixtures.
  //
  // The FIXTURE pool keeps working and is pointed at the class that actually holds fixtures. Dedup is
  // off here: a rig legitimately has two fixtures labelled the same way, and collapsing them would
  // make the pool show fewer fixtures than the show contains.
  out.presets.clear();
  out.fixtures = collect_names(45, /*deduplicate=*/false);

  // PRESETS, now from their real objects. The chain was read out of the file:
  //   class 62 (DB_PRESET_POOL_COLLECT_COLLECT) -> class 64 children, one per preset TYPE, in the
  //   console's order -> class 65 (DB_PRESET) the presets themselves.
  // A preset is addressed "<type>.<slot>", the way the desk addresses it.
  //
  // The type NAMES come from class 31 (DB_PRESET_TYPE), which stores "ALL", "DIMMER", "POSITION",
  // "GOBO", "COLOR", "BEAM", "FOCUS", "CONTROL", "SHAPERS", "VIDEO" in that order. The numbering
  // was proven by agreement rather than assumption: the colour presets in mean girls ("red", "blue",
  // "cyan") fall under type 5, and type 5 is COLOR; the mover presets ("wash move", "spot move") fall
  // under type 3, and type 3 is POSITION. Two independent facts, one conclusion.
  {
    // Collected WITH payload offsets first, then sorted, then numbered. The tree walk pushes children in
    // reverse sibling order, so numbering during the walk produced "Video, Shapers, ..., All" -- labels
    // in exactly the wrong order, which would have attached every type name to the wrong type number.
    // The console's numbering is its storage order, and storage order is the payload offset.
    struct OffsetType {
      std::size_t offset = 0;
      gma2port::PresetType type;
    };
    std::vector<OffsetType> found_types;
    {
      std::vector<const gma2::TreeNode*> stack;
      for (const auto& r : roots)
        stack.push_back(&r);
      while (!stack.empty()) {
        const auto* n = stack.back();
        stack.pop_back();
        if (n->record.class_id == 31) {
          auto one = gma2port::read_preset_types(container.bytes.data(), container.bytes.size(),
                                                 static_cast<std::uint32_t>(n->record.payload_offset),
                                                 n->record.end_offset);
          for (auto& t : one)
            found_types.push_back({n->record.payload_offset, std::move(t)});
        }
        for (const auto& ch : n->children)
          stack.push_back(&ch);
      }
    }
    std::sort(found_types.begin(), found_types.end(),
              [](const OffsetType& a, const OffsetType& b) { return a.offset < b.offset; });
    std::vector<gma2port::PresetType> types;
    for (auto& f : found_types) {
      f.type.number = static_cast<std::uint32_t>(types.size() + 1);
      types.push_back(std::move(f.type));
    }
    gma2port::PresetPoolInput pin;
    std::function<void(const gma2::TreeNode&)> find_pool = [&](const gma2::TreeNode& n) {
      if (n.record.class_id == 62) {
        for (const auto& type_node : n.children) {
          if (type_node.record.class_id != 64)
            continue;
          std::vector<std::string> slots;
          std::vector<std::string> labels;
          for (const auto& p : type_node.children) {
            if (p.record.class_id != 65)
              continue;
            const auto nm = gma2::read_object_name(container, p.record);
            // An unnamed preset still occupies its slot: dropping it would renumber every preset
            // after it, silently pointing the user at the wrong object.
            slots.push_back(nm ? *nm : std::string());
            labels.push_back(gma2port::read_preset_label(
                container.bytes.data(), container.bytes.size(),
                static_cast<std::size_t>(p.record.payload_offset),
                static_cast<std::size_t>(p.record.end_offset)));
          }
          pin.labels_by_type.push_back(std::move(labels));
          pin.slots_by_type.push_back(std::move(slots));
        }
        return;
      }
      for (const auto& c : n.children)
        find_pool(c);
    };
    for (const auto& r : roots)
      find_pool(r);
    const auto entries = gma2port::build_preset_entries(pin, types);
    for (const auto& e : entries)
      out.presets.push_back(PoolItem{e.number,
                                     e.name.empty() ? std::string("(unnamed)") : e.name, false});
// The pool's own vocabulary, kept so a cell can say "COLOR" and the command line can resolve it.
    for (const auto& t : types)
      out.preset_type_names.push_back(t.pretty.empty() ? t.name : t.pretty);
    std::fprintf(stderr, "preset-decode: types=%zu presets=%zu\n", types.size(),
                 out.presets.size());
  }
  // §B4: the other pool kinds. The class ids were measured on two real shows by walking the decoded
  // tree and reading the names each class carries (see ui.hpp); a class whose names are not readable
  // yields an empty list, so the pool says it is empty instead of drawing invented cells.
  if(!decode_native_group_pool(container,out))
    std::fprintf(stderr,"native groups: unsupported group pool framing/version\n");
  // CORRECTED TWICE, and the second correction is the one that fixed the pool.
  //
  // First correction: DB_EFFECT is class 81, not 78. Class 78 is the effect FORM library (Sin, Cos,
  // Ramp, Phase 1..3, Random) -- waveforms, not pool objects. evidence/show-registry.tsv names the
  // real classes: DB_EFFECT_POOL_COLLECT 79, DB_EFFECT_POOL 80, DB_EFFECT 81.
  //
  // That alone still listed the wrong objects at the wrong numbers: a walk over every class-81 record
  // in the show deduplicated 63 records to 31 names and put "Dimmer Sin" first, where the desk has it
  // fourth. The reason is structural, not cosmetic: the pool is a NESTED chain 79 -> 80 -> 81, and the
  // show also carries per-cue copies, so "every class-81 anywhere" is neither the pool's contents nor
  // its order.
  //
  // decode_effect_pool() reads the chain the way the file states it and numbers slots by position.
  // Measured against the desk on the same show: slots 1 and 15 empty, 4 = "Dimmer Sin", 12 = "RGB
  // Chase", 27 = "P/T Circle" -- the three points the A/B test asked about, now equal.
  out.effects = decode_effect_pool(container, roots);
  // Macro pool is 87 -> 89 (DB_MACRO), NOT class 93 (which is DB_SEQUENCE): see decode_macro_pool.
  out.macros = decode_macro_pool(container, roots);
  // §B4: DB_TIMER is class 297 (DB_TIMER_POOL is 296), per evidence/show-registry.tsv. The Timer pool
  // was wired to `nullptr`, so it was permanently empty even in a show that defines timers.
  out.timers = collect_names(297);

  // §A3 Select Mask: the show's own filter objects. Read here rather than in the options dialog so the
  // dropdown and any future mask work see the SAME list, and so a show with no filters says so instead
  // of showing an empty list that could mean "not decoded".
  out.filters = read_filters(container).filters;

  // Fixture types the show defines (class 35). Each record carries three consecutive u32-length
  // strings: the display name at payload +28, the short name right after it, then the
  // manufacturer. Measured on mean girls: "Cyan 6000XE" / "C6000XE1" / "Silver Star" and the same
  // display name again with short "C6000XE5" — two distinct types, which is why the short name is
  // read and drawn instead of declaring the duplicate a decode error. The short name is also the
  // suffix of the fixture type's template fixture ("[Preset] C6000XE1").
  //
  // Sorted by payload offset so the order is the console's own, not the tree walk's. The walk
  // pushes children in a different order than the file stores them, and a name list that
  // reshuffles between runs is a list a user cannot point at reliably.
  {
    struct TypeRec {
      std::size_t offset = 0;
      ShowSummary::FixtureTypeInfo info;
    };
    std::vector<TypeRec> found;
    std::function<void(const gma2::TreeNode&)> walk = [&](const gma2::TreeNode& n) {
      if (n.record.class_id == kFixtureTypeClass) {
        const std::size_t payload = n.record.payload_offset;
        const std::size_t end = n.record.end_offset;
        auto read_str = [&](std::size_t& at) -> std::string {
          if (at + 4 > end)
            return {};
          const std::uint32_t len = word_at(container.bytes, at);
          at += 4;
          if (len == 0 || at + len > end)
            return {};
          std::string s;
          s.reserve(len);
          for (std::uint32_t i = 0; i < len; ++i)
            s.push_back(static_cast<char>(container.bytes[at + i]));
          at += len;
          return s;
        };
        std::size_t at = payload + 24;
        const std::uint32_t name_len = at + 4 <= end ? word_at(container.bytes, at) : 0;
        // The name is length-prefixed at +24 (verified against every class-35 record in the real
        // shows); an empty name is the blank template record the show keeps and is not a type.
        if (name_len != 0 && payload + 28 + name_len <= end) {
          ShowSummary::FixtureTypeInfo info;
          info.name = read_str(at);
          if (!info.name.empty()) {
            info.short_name = read_str(at);
            info.manufacturer = read_str(at);
            info.display = info.name;
            found.push_back({payload, info});
          }
        }
      }
      for (const auto& child : n.children)
        walk(child);
    };
    for (const auto& r : roots)
      walk(r);
    std::sort(found.begin(), found.end(),
              [](const TypeRec& a, const TypeRec& b) { return a.offset < b.offset; });
    // Disambiguate duplicate display names by their short name (the desk's own identifier); if two
    // records still collide (mean girls has two "LED RGB 180 V2" both short "LEDRGB18" but of
    // different payload size 2652/2656 and content), number them so the list shows both rows
    // rather than hiding that the show defines two types under one name.
    for (std::size_t i = 0; i < found.size(); ++i) {
      bool duplicate_name = false;
      for (std::size_t j = 0; j < found.size(); ++j)
        if (i != j && found[j].info.name == found[i].info.name)
          duplicate_name = true;
      if (!duplicate_name) {
        found[i].info.display = found[i].info.name;
        continue;
      }
      std::string label = found[i].info.name;
      if (!found[i].info.short_name.empty() && found[i].info.short_name != found[i].info.name)
        label += " (" + found[i].info.short_name + ")";
      // Ordinal among records whose (name, short) pair is identical.
      std::size_t same = 0;
      for (std::size_t j = 0; j <= i; ++j)
        if (found[j].info.name == found[i].info.name &&
            found[j].info.short_name == found[i].info.short_name)
          ++same;
      if (same > 1)
        label += " #" + std::to_string(same);
      found[i].info.display = label;
    }
    for (const auto& t : found) {
      out.fixture_types.push_back(t.info.name);
      out.fixture_type_infos.push_back(t.info);
    }
  }

  // Real attribute names, in the console's own order. The record carries a length at
  // +24 and the name right after it; both were measured on mean girls, where this
  // yields 233 names starting DIM, STROBEINTENSITY, DIMMERCURVE, PAN, TILT. Reading
  // them means the vocabulary comes from the show, so the same binary describes a rig
  // whose attributes and channel layout are nothing like ours; a hardcoded list would
  // only ever fit the show it was written against.
  {
    std::vector<const gma2::TreeNode*> stack;
    for (const auto& r : roots)
      stack.push_back(&r);
    // The walk is depth-first and push-back order would reverse siblings, so the
    // names are collected with their payload offset and sorted by it afterwards: the
    // console's numbering is its storage order, and a reordered list would silently
    // attach the wrong name to a channel index.
    struct AttrRow {
      std::size_t offset;
      std::string name;
      std::uint32_t index;
    };
    std::vector<AttrRow> found;
    while (!stack.empty()) {
      const auto* n = stack.back();
      stack.pop_back();
      if (n->record.class_id == 33) {
        const std::size_t p = n->record.payload_offset;
        const auto end=n->record.end_offset;
        if(p>end || end>container.bytes.size() || end-p<28)continue;
        const std::uint32_t len = word_at(container.bytes, p + 24);
        if (len > 0 && len < 64 && len <= end-p-28) {
          std::string name;
          for (std::uint32_t i = 0; i < len; ++i) {
            const auto ch = static_cast<unsigned char>(container.bytes[p + 28 + i]);
            if (ch < 32 || ch > 126)
              break;
            name.push_back(static_cast<char>(ch));
          }
          if (name.size()==len) {
            // Body starts after the length-prefixed name and pretty name: u32 0x18, then
            // attribute_index at body+4. Measured on theatre/vpu/deepseek. When the magic is not
            // 0x18 the index stays unassigned so a filter never matches the wrong attribute.
            const std::size_t after = p + 28 + len;
            std::uint32_t index = 0xffffffffu;
            if (end-after>=4) {
              const std::uint32_t pretty_len = word_at(container.bytes, after);
              const std::size_t body = after + 4 + pretty_len;
              if (pretty_len<=end-after-4 && body<=end && end-body>=8 &&
                  word_at(container.bytes, body) == 0x18u)
                index = word_at(container.bytes, body + 4);
            }
            found.push_back({p, name, index});
          }
        }
      }
      for (const auto& ch : n->children)
        stack.push_back(&ch);
    }
    std::sort(found.begin(), found.end(),
              [](const auto& a, const auto& b) { return a.offset < b.offset; });
    for (const auto& row : found) {
      out.attribute_names.push_back(row.name);
      out.attribute_indices.push_back(row.index);
    }
  }

  return out;
}

namespace {

constexpr std::uint32_t kFixtureClass = 45;
constexpr std::uint32_t kChannelClass = 47;
// A channel's own DMX address, 0-based. Present on channels that hang directly off
// a fixture; measured contiguous across every multi-channel fixture in mean girls.
// Channel-definition ID, not an attribute row: use only for template signatures.
constexpr std::size_t kChannelDefinitionId = 36;

} // namespace

std::size_t load_patch_from(const ShowSummary& summary, PatchTable& patch) {
  // Use the same verified-or-refused block map as cue playback.
  const auto container = gma2::read_container(summary.file);
  const auto roots = gma2::build_tree(container);

  // Fixture TYPE resolution (class 35 <-> class 45). Measured on four shows:
  //  - A fixture type's template fixture is named "[Preset] <short name>", where <short name> is
  //    the second string of its class-35 record ("Cyan 6000XE"/"C6000XE1", "Dimmer"/"Dim").
  //    Mean girls: 10 templates / 10 types, 1:1 by short name.
  //  - Every operator fixture copies its type's channel layout: its class-47 channels carry the
  //    same sorted-attribute-index signature as the template. Verified 164/164 real fixtures on
  //    mean girls and 73/73 on for_my_deepseek; theatre's 6 misses are 0-channel placeholder
  //    fixtures that carry no patch, so every PATCHED fixture resolves.
  // This is why the Patch table no longer has to print DIMMER for every show fixture.
  std::map<std::string, std::string> type_of_short;
  for (const auto& info : summary.fixture_type_infos)
    if (!info.short_name.empty())
      type_of_short.emplace(info.short_name, info.name); // first record wins

  auto fixture_signature = [&](const gma2::TreeNode& fixture) {
    std::vector<std::uint32_t> indices;
    std::function<void(const gma2::TreeNode&)> collect = [&](const gma2::TreeNode& m) {
      if (m.record.class_id == kChannelClass) {
        if(m.record.payload_offset>m.record.end_offset || m.record.end_offset>container.bytes.size() || m.record.end_offset-m.record.payload_offset<40)return;
        const auto idx = word_at(container.bytes, m.record.payload_offset + kChannelDefinitionId);
        if (idx != 0xffffffffu)
          indices.push_back(idx);
      }
      for (const auto& child : m.children)
        collect(child);
    };
    for (const auto& child : fixture.children)
      collect(child);
    std::sort(indices.begin(), indices.end());
    indices.erase(std::unique(indices.begin(), indices.end()), indices.end());
    // Prefix the channel COUNT: two types may share the same attribute set while differing in
    // channel count (mean girls' 35-channel "WASH Test 35Ch" has a 22-channel mode), and matching
    // on the attribute set alone would label such a fixture as the wrong mode.
    std::string key = std::to_string(indices.size());
    key.push_back('|');
    for (const std::uint32_t idx : indices) {
      key += std::to_string(idx);
      key.push_back(',');
    }
    return key;
  };

  std::map<std::string, std::string> type_of_signature;
  std::function<void(const gma2::TreeNode&)> gather_templates = [&](const gma2::TreeNode& n) {
    if (n.record.class_id == kFixtureClass) {
      if (const auto nm = gma2::read_object_name(container, n.record)) {
        constexpr const char* kPrefix = "[Preset] ";
        if (nm->rfind(kPrefix, 0) == 0) {
          const std::string short_name = nm->substr(std::strlen(kPrefix));
          auto it = type_of_short.find(short_name);
          if (it != type_of_short.end())
            type_of_signature.emplace(fixture_signature(n), it->second);
        }
      }
    }
    for (const auto& child : n.children)
      gather_templates(child);
  };
  for (const auto& r : roots)
    gather_templates(r);

  const auto resolved = gma2::resolve_native_patch(container, roots);
  const auto positions = native_stage_positions(container,roots);
  // Collected first, numbered afterwards. The console numbers fixtures in DMX order,
  // not in tree order, and that can only be applied once every address is known.
  std::vector<std::pair<PatchEntry, bool>> collected;
  // Start address -> resolved fixture type; applied to the table after the numbering pass.
  std::map<std::uint32_t, std::string> type_by_address;
  // The show's own Fixture ID and Channel ID, read from class 45 right after the name:
  // [u32 0x30][u32 fixture_id][u32 channel_id]. Measured against every PATCHED class-45 record in the
  // real shows: mean girls 159/170 non-zero (templates and one blank-named dimmer carry 0), theatre
  // 57/70, deepseek 72/83, vpu 3/7 (channel_id 0 throughout). Mean girls `Balc WASH 1` -> 101/101,
  // matching the onPC screenshot's fixture 101; `LEDRGB18 1` -> 667/91, the two identifiers differ.
  // The marker word guards the read: a record whose name is followed by anything else keeps 0/0
  // rather than taking neighbouring bytes as ids.
  auto read_ids_after_name = [&](const gma2::TreeNode& n, const std::string& name,
                                 std::uint32_t& fid, std::uint32_t& cid) {
    fid = 0;
    cid = 0;
    if (name.empty())
      return;
    const std::size_t begin = n.record.payload_offset;
    const std::size_t end = n.record.end_offset;
    if (name.size() + 12 > end - begin)
      return;
    for (std::size_t at = begin; at + name.size() + 12 <= end; ++at) {
      if (std::memcmp(container.bytes.data() + at, name.data(), name.size()) != 0)
        continue;
      const std::size_t after = at + name.size();
      if (word_at(container.bytes, after) != 0x30u)
        continue;
      fid = word_at(container.bytes, after + 4);
      cid = word_at(container.bytes, after + 8);
      return;
    }
  };
  std::size_t refused = 0;
  for (const auto& fixture : resolved) {
    const bool valid = fixture.status == gma2::NativePatchStatus::Valid;
    if (fixture.status == gma2::NativePatchStatus::Refused)
      ++refused;
    // Keep a known base in the numbering order even when its block is refused.
    if (fixture.base == 0)
      continue;
    const auto& n = *fixture.fixture;
    // The fixture's NAME is read through `read_object_name`, which knows both body layouts. A fixed
    // length-at-+24 / bytes-at-+28 pair is right for the LEGACY layout and wrong for the modern one:
    // measured on `for_my_deepseek`, the fixed pair returns nothing (the length word is zero there) while
    // `read_object_name` names 82 of 83 class-45 records, and 174/174 on mean girls. With the fixed pair
    // the Fixture Sheet printed "U1 @ 1 +11" (the DMX destination) where its Name column belongs.
    std::string fixture_name;
    if (const auto nm = gma2::read_object_name(container, n.record))
      fixture_name = *nm;
    std::uint32_t show_fixture_id = 0;
    std::uint32_t show_channel_id = 0;
    read_ids_after_name(n, fixture_name, show_fixture_id, show_channel_id);
    const auto base = fixture.base;
    const auto channels = fixture.channels.size();
    // The fixture number is NOT read from the file and must not be taken from the
    // tree walk. It is derived from the patch: the console numbers fixtures by
    // ascending DMX address. Verified against a real operator's own numbering of
    // mean girls -- sorting by address reproduces it exactly:
    //
    //     addr=1  fp=8   <- fixture 101        addr=19 fp=14 <- fixture 103
    //     addr=9  fp=10  <- fixture 102        addr=34 fp=5  <- fixture 104
    //
    // That is why the number 101 appears nowhere in the file -- measured: no such
    // dword in any of the 174 fixture payloads, in the header words, in the whole
    // 8.8 MB container, or in the class 91 id records. The number is computed.
    //
    // Deriving it from the address rather than hardcoding a show's handles is what
    // keeps this a general program: a scheme fitted to one show would be useless on
    // the next one, which is exactly the "learn a new program" outcome this port
    // exists to avoid.
    PatchEntry entry;
    entry.fixture = 0; // assigned after the sort, in address order
    entry.universe = 1;
    entry.address = static_cast<std::uint16_t>(base);
    entry.footprint = static_cast<std::uint16_t>(channels > 512 ? 512 : channels);
    entry.name = fixture_name;
    entry.fixture_id = show_fixture_id;
    entry.channel_id = show_channel_id;
    if (const auto it=positions.find(n.record.payload_offset);it!=positions.end()) entry.stage_position=it->second;
    // The fixture's type, resolved from the show itself (see the template scan above): a
    // "[Preset] <short>" fixture IS the type's template, an operator fixture matches a template
    // by its channel-attribute signature. Unresolved stays EMPTY rather than defaulting to
    // DIMMER -- a fabricated type is worse than a blank cell an operator can see is missing.
    std::string fixture_type;
    if (fixture_name.rfind("[Preset] ", 0) == 0) {
      auto it = type_of_short.find(fixture_name.substr(std::strlen("[Preset] ")));
      if (it != type_of_short.end())
        fixture_type = it->second;
    } else {
      auto it = type_of_signature.find(fixture_signature(n));
      if (it != type_of_signature.end())
        fixture_type = it->second;
    }
    if (!fixture_type.empty())
      type_by_address.emplace(base, fixture_type);
    collected.emplace_back(entry, valid);
  }

  // Preserve holes for refused blocks with known base, without mapping them.
  // Port fixture numbers remain address-ordered, not proven onPC IDs.
  std::stable_sort(collected.begin(), collected.end(),
                   [](const auto& a, const auto& b) { return a.first.address < b.first.address; });
  if (refused != 0)
    std::fprintf(stderr, "native patch: refused %zu ambiguous/nonrepresentable fixture block(s)\n", refused);
  std::size_t added = 0;
  int number = 0;
  for (auto& [entry, valid] : collected) {
    entry.fixture = ++number;
    if (valid && patch.set(entry)) {
      ++added;
      auto ty = type_by_address.find(static_cast<std::uint32_t>(entry.address));
      if (ty != type_by_address.end())
        patch.set_type(entry.fixture, ty->second);
    }
  }
  return added;
}

std::size_t load_channel_attributes(const ShowSummary& summary, const PatchTable& patch,
                                    std::map<std::pair<int, int>, std::string>& out) {
  const auto container = gma2::read_container(summary.file);
  const auto roots = gma2::build_tree(container);
  if (summary.attribute_names.empty())
    return 0; // no attribute table in this show; nothing to link

  const auto definitions=native_channel_definitions(container,roots,summary.attribute_names,summary.attribute_indices);
  std::size_t linked = 0;
  for (const auto& fixture : gma2::resolve_native_patch(container, roots)) {
    if (fixture.status != gma2::NativePatchStatus::Valid)
      continue;
    const auto entry = std::find_if(patch.entries().begin(), patch.entries().end(),
        [&](const PatchEntry& e) {
          return e.universe == 1 && e.address == fixture.base &&
                 e.footprint == fixture.channels.size();
        });
    if (entry == patch.entries().end())
      continue;
    for (std::size_t i = 0; i < fixture.channels.size(); ++i) {
      const auto* node = fixture.channels[i];
      const auto attr=native_channel_attribute(container,*node,definitions);
      if(!attr)continue;
      const auto offset = static_cast<int>(fixture.addresses[i] - fixture.base);
      out[std::make_pair(entry->fixture, offset)] = *attr;
      ++linked;
    }
  }
  return linked;
}

bool is_port_show(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  constexpr std::string_view magic = "gma2port-show ";
  char buf[magic.size()] = {};
  in.read(buf, sizeof buf);
  return in.gcount() == static_cast<std::streamsize>(sizeof buf) &&
         std::string_view(buf, sizeof buf) == magic;
}

ShowSummary summarize_port(const std::string& path, const Console& console,
                           const Programmer& programmer, const ExecutorBank& bank) {
  ShowSummary out;
  out.file = path;
  out.version = "gma2port-show 2";
  out.show_name = std::filesystem::path(path).stem().string();
  out.levels_reliable = true;
  std::map<int, gma2::SequenceEntry> sequences;
  for (const auto& cue : console.cues()) {
    auto& seq = sequences[cue.sequence];
    seq.position = static_cast<std::size_t>(cue.sequence);
    gma2::CueEntry entry;
    entry.position = static_cast<std::size_t>(cue.number);
    if (!cue.label.empty())
      entry.name = cue.label;
    entry.timing.recovered = true;
    entry.timing.in_fade = cue.timing.fade;
    entry.timing.in_delay = cue.timing.delay;
    entry.timing.out_fade = cue.timing.out_fade;
    entry.timing.out_delay = cue.timing.out_delay;
    seq.cues.push_back(std::move(entry));
  }
  for (const auto& executor : bank.executors())
    if (executor.sequence > 0) {
      auto& seq = sequences[executor.sequence];
      seq.position = static_cast<std::size_t>(executor.sequence);
      if (!executor.label.empty() && !seq.name)
        seq.name = executor.label;
    }
  for (auto& [number, seq] : sequences) {
    std::sort(seq.cues.begin(), seq.cues.end(), [](const auto& a, const auto& b) {
      return a.position < b.position;
    });
    const auto n = std::to_string(number);
    out.sequences.push_back({n, seq.name.value_or("SEQUENCE " + n), false});
    for (const auto& cue : seq.cues) {
      const auto c = std::to_string(cue.position);
      out.cues.push_back({n + "." + c, cue.name.value_or("CUE " + c), false});
      out.cue_sequences.push_back(seq.position);
      out.cue_timings.push_back(cue.timing);
    }
    out.hierarchy.push_back(std::move(seq));
  }
  for (const auto& entry : console.patch().entries()) {
    const auto n = std::to_string(entry.fixture);
    out.fixtures.push_back({n, entry.name.empty() ? "FIXTURE " + n : entry.name, false});
  }
  std::set<std::string> types, attrs;
  for (const auto& [fixture, type] : console.patch().types()) {
    static_cast<void>(fixture);
    if (!type.empty())
      types.insert(type);
  }
  out.fixture_types.assign(types.begin(), types.end());
  out.channel_attributes = console.patch().channel_attributes();
  for (const auto& [key, name] : out.channel_attributes) {
    static_cast<void>(key);
    attrs.insert(name);
  }
  for (const auto& type : types)
    if (const auto* profile = find_profile(type); profile && profile->imported)
      for (const auto& slot : profile->slots)
        attrs.insert(slot.name);
  out.attribute_names.assign(attrs.begin(), attrs.end());
  out.attribute_indices.assign(attrs.size(), 0xffffffffu);
  for (const auto& [number, fixtures] : programmer.groups()) {
    const auto n = std::to_string(number);
    auto label = programmer.group_label(number);
    if (label.empty())
      label = "GROUP " + n;
    out.groups.push_back({n, label, false});
    static_cast<void>(fixtures);
  }
  for (const auto& [key, preset] : programmer.presets()) {
    static_cast<void>(preset);
    const auto addr = Programmer::preset_address_text(key);
    auto label = programmer.preset_label(key);
    out.presets.push_back({addr, label.empty() ? "PRESET " + addr : label, false});
  }
  for (const auto& e : console.effects().effects())
    out.effects.push_back({std::to_string(e.number), e.name.empty()?"Effect "+std::to_string(e.number):e.name, false});
  for (const auto& [number, commands] : console.macros()) {
    static_cast<void>(commands);
    const auto n = std::to_string(number);
    out.macros.push_back({n, "MACRO " + n, false});
  }
  for (const auto& [number, timer] : console.timers())
    out.timers.push_back({std::to_string(number), timer.name, false});
  return out;
}

ShowSummary load_port_summary(const std::string& path) {
  Console console;
  Programmer programmer;
  ExecutorBank bank;
  console.set_executors(&bank);
  Command command;
  command.kind = CommandKind::Load;
  command.path = path;
  const auto loaded = console.apply(command, programmer);
  if (!loaded.ok)
    throw std::runtime_error(loaded.message);
  auto summary = summarize_port(path, console, programmer, bank);
  std::ifstream in(path, std::ios::binary);
  std::string header;
  if (std::getline(in, header))
    summary.version = header;
  return summary;
}

} // namespace gma2port
