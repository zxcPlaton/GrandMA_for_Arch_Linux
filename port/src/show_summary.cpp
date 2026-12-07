#include "gma2port/show_summary.hpp"
#include "gma2/cue.hpp"
#include "gma2/show_file.hpp"
#include "gma2/tree.hpp"

#include <set>
#include <string>

namespace gma2port {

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
  const auto collect_names = [&](std::uint32_t class_id) {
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
        if (nm && !nm->empty() && seen.insert(*nm).second)
          items.push_back(PoolItem{"", *nm, false});
      }
      for (const auto& ch : n->children)
        stack.push_back(&ch);
    }
    return items;
  };
  out.presets = collect_names(45);
  out.fixtures = collect_names(57);

  return out;
}

} // namespace gma2port
