#include "gma2port/show_load.hpp"
#include "gma2port/native_channel_attributes.hpp"

#include "gma2/container.hpp"
#include "gma2/tree.hpp"
#include "gma2port/presets.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <map>

namespace gma2port {

namespace {
// Cue numbers come from the show's own order inside the sequence. Store them as
// 1,2,3... because the reader recovers the cue NAME but not a stored cue number,
// and inventing a numbering that contradicts the file would be worse than using
// position, which is at least the order an operator sees in the browser.
int cue_number_of(const gma2::CueEntry& cue) {
    return static_cast<int>(cue.position);
}

FadeTiming timing_of(const gma2::CueEntry& cue) {
    FadeTiming t;
    // Only the proven slots, and only for a canonical part body. A longer body
    // means 0x2c..0x38 hold something else -- measured in theatre_demo_show, where
    // 198..228-byte parts hold garbage floats there. When the reader refuses, the
    // timing stays unset and the console uses its default fade, which is honest.
    if (cue.timing.recovered) {
        if (cue.timing.in_fade)
            t.fade = cue.timing.in_fade;
        t.out_fade=cue.timing.out_fade;
        t.out_delay=cue.timing.out_delay;
        if (cue.timing.in_delay)
            t.delay = cue.timing.in_delay;
    }
    return t;
}
} // namespace

std::size_t load_cues_into(Console& console, const ShowSummary& summary) {
    std::size_t installed = 0;
    // Show sequences are numbered by their order in the show, the same number the
    // executor bank is assigned by. Using anything else would make an executor point
    // at a sequence the console has never heard of.
    int sequence = 0;
    for (const auto& seq : summary.hierarchy) {
        ++sequence;
        // Decoded levels for this sequence. Two gates apply before anything reaches a
        // cue:
        //
        //   1. the individual cue must be trusted. The decoder marks a cue untrusted
        //      when two of its records resolve to one address -- writing both would let
        //      the later win silently. Trust is per cue, not per show, so one broken cue
        //      no longer darkens 314 good ones.
        //   2. the value must lie in 0..100. The percent flag is NOT the test: colour
        //      records carry percentages without that bit set. Measured in mean girls:
        //      COLORHSB1/2/3, COLORHSBO and COLORRGB* all arrive with the flag clear and
        //      values in 0..100, and the old `if (!level.percent) continue;` below threw
        //      all 4144 of them away -- so colour from the show never reached the wire.
        //      Pan/tilt angles are in degrees, typically negative, and are still refused
        //      by the range check instead of being clamped onto a channel.
        const auto seq_it = summary.levels.find(static_cast<std::size_t>(sequence));
        for (const auto& cue : seq.cues) {
            StoredCue stored;
            stored.sequence = sequence;
            stored.number = cue_number_of(cue);
            stored.timing = timing_of(cue);
            if (cue.name)
                stored.label = *cue.name;

            if (seq_it != summary.levels.end()) {
                const std::size_t position = cue.position;
                for (const auto& decoded : seq_it->second) {
                    if (decoded.cue_position != position)
                        continue;
                    if (!decoded.trusted)
                        break;
                    for (const auto& level : decoded.levels) {
                        // Range, not flag: see the note above. -270 (a wheel or spin angle)
                        // is refused here; 65.82 (a real COLORRGB2 level) is kept.
                        //
                        // NaN is refused EXPLICITLY. Measured: surpriz carries 198 NaN
                        // levels and for_my_deepseek 14. They happen to be dropped today
                        // only because every comparison against NaN is false, so
                        // `nan < 0 || nan > 100` is false and the check passes -- and the
                        // NaN would then be cast to a uint8 channel value. Stating the
                        // test keeps the behaviour from resting on a comparison quirk.
                        if (!std::isfinite(level.value))
                            continue;
                        if (level.value < 0.0f || level.value > 100.0f)
                            continue;
                        // The decoder reports a 1-based DMX address. Levels from a show
                        // file are addresses, not fixture numbers, so they belong in
                        // `channels`, the map that bypasses the patch. Storing them in
                        // `values` made every show cue play dark: the console looked up
                        // address 50 as fixture 50, the patch had no fixture 50, and an
                        // empty frame went out. Measured before this fix:
                        // theatre_demo_show, Go cue 2, universe 1 nonzero = 0.
                        stored.channels[static_cast<int>(level.address)] =
                            static_cast<double>(level.value);
                    }
                    break;
                }
            }

            // Levels are written as raw channel values because the show gives DMX
            // addresses, not fixture attributes. A cue with timing and no picture is
            // still what gets stored when the show carried no levels for it.
            console.put_cue(stored);
            ++installed;
        }
    }
    return installed;
}

// Map actual DB_GROUP.Subfixtures references through verified class-46 owners
// and the same valid contiguous patch block used for native cue playback.
// Never interpret an internal ID as a user Fixture ID, positional number or DMX address.
std::size_t install_native_groups(Programmer& programmer,const ShowSummary& summary,
    const PatchTable& patch,const gma2::Container& c,const std::vector<gma2::TreeNode>& tree) {
    struct Owner {std::size_t fixture, record; int number;};
    std::map<std::uint32_t,std::vector<Owner>> owners;
    std::map<std::size_t,std::set<std::uint32_t>> fixture_links;
    std::set<std::size_t> bad;
    const auto u=[&](std::size_t p){std::uint32_t v=0;for(unsigned i=0;i<4;++i)v|=std::to_integer<std::uint32_t>(c.bytes[p+i])<<(i*8);return v;};
    const auto range=[&](std::size_t p,std::size_t e,std::size_t size){return p<=e&&e<=c.bytes.size()&&size<=e-p;};
    for(const auto& block:gma2::resolve_native_patch(c,tree)){
        const auto& parent=*block.fixture; const auto f=parent.record.payload_offset,e=parent.record.end_offset;
        int number=0;
        if(block.status==gma2::NativePatchStatus::Valid){
            for(const auto& p:patch.entries())if(p.universe==1&&p.address==block.base&&p.footprint==block.channels.size()){
                if(number){number=0;break;}number=p.fixture;
            }
        }
        const auto own=[&](std::size_t start,std::size_t end){
            if(!range(start,end,40)||u(start+28)!=0x90||!u(start+32)||u(start+32)!=u(start+36)){bad.insert(f);return;}
            const auto id=u(start+32);auto& list=owners[id];
            if(std::none_of(list.begin(),list.end(),[&](const Owner& o){return o.fixture==f&&o.record==start;}))list.push_back({f,start,number});
            fixture_links[f].insert(id);
        };
        // Same proven class-46 inline framing as native_stage_positions. For
        // recognized explicit children, use actual child endpoints instead.
        if(range(f,e,28)){
            auto len=u(f+24);if(len<=e-f-28){auto tail=f+28+len;
                if(range(tail,e,76)&&u(tail+64)==46){
                    if(u(tail+68)==e&&u(tail+72)==0)own(tail+76,e);else bad.insert(f);
                }
            }
        }
        for(const auto& ch:parent.children)if(ch.record.class_id==46)own(ch.record.payload_offset,ch.record.end_offset);
    }
    std::map<int,std::vector<int>> groups;std::map<int,std::string> labels;
    std::size_t refused=0;
    for(const auto& [slot,refs]:summary.group_subfixture_ids){
        std::vector<int> members;std::set<int> seen;bool valid=!refs.empty();
        for(auto id:refs){
            auto it=owners.find(id);
            if(it==owners.end()||it->second.size()!=1){valid=false;break;}
            const auto& owner=it->second.front();
            // Subfixture-specific selection is not represented by the native
            // programmer. A multipart fixture must not be silently selected whole.
            if(!owner.number||bad.count(owner.fixture)||fixture_links[owner.fixture].size()!=1||!seen.insert(owner.number).second){valid=false;break;}
            members.push_back(owner.number);
        }
        if(!valid){if(!refs.empty())++refused;continue;}
        groups.emplace(slot,std::move(members));
    }
    for(const auto& card:summary.groups){try{auto k=std::stoi(card.number);if(groups.count(k))labels.emplace(k,card.name);}catch(const std::exception&){} }
    const auto count=groups.size();programmer.set_groups(std::move(groups));programmer.set_group_labels(std::move(labels));
    if(count||refused)std::fprintf(stderr,"native groups: installed %zu, refused %zu unresolved/ambiguous memberships\n",count,refused);
    return count;
}

std::size_t load_presets_into(Programmer& programmer, const ShowSummary& summary,
                              const PatchTable& patch) {
    if (summary.file.empty() || summary.file == "demo show")
        return 0;
    const auto container = gma2::read_container(summary.file);
    if (container.bytes.empty())
        return 0;
    const auto tree = gma2::build_tree(container);
    (void)install_native_groups(programmer,summary,patch,container,tree);
    const auto definitions=native_channel_definitions(container,tree,summary.attribute_names,summary.attribute_indices);

    // Channel id -> (fixture number, attribute name). Same DFS ordering as the cue level decoder:
    // each class-47 channel in the tree walk is one id. Fixture number comes from the patch entry
    // sharing the fixture's start address, exactly like load_channel_attributes.
    std::map<std::uint32_t, std::pair<int, std::string>> channel_map;
    std::uint32_t next_channel_id = 0;
    for (const auto& block : gma2::resolve_native_patch(container, tree)) {
        const auto entry = std::find_if(patch.entries().begin(), patch.entries().end(),
            [&](const PatchEntry& e) {
                return block.status == gma2::NativePatchStatus::Valid &&
                       e.universe == 1 && e.address == block.base &&
                       e.footprint == block.channels.size();
            });
        for (const auto* node : block.channels) {
            if (entry != patch.entries().end()) {
                if(const auto attr=native_channel_attribute(container,*node,definitions))
                    channel_map.emplace(next_channel_id,std::make_pair(entry->fixture,*attr));
            }
            ++next_channel_id;
        }
    }

    std::map<int, Programmer::Preset> presets;
    std::map<int, std::string> labels;
    std::size_t installed = 0;
    std::function<void(const gma2::TreeNode&)> walk = [&](const gma2::TreeNode& n) {
        if (n.record.class_id == 62) {
            std::uint32_t type = 0;
            for (const auto& type_node : n.children) {
                if (type_node.record.class_id != 64)
                    continue;
                ++type;
                std::uint32_t slot = 0;
                for (const auto& p : type_node.children) {
                    if (p.record.class_id != 65)
                        continue;
                    ++slot;
                    const auto values = read_preset_values(
                        container.bytes.data(), container.bytes.size(),
                        static_cast<std::size_t>(p.record.payload_offset),
                        static_cast<std::size_t>(p.record.end_offset), type);
                    if (values.empty())
                        continue;
                    Programmer::Preset preset;
                    for (const auto& v : values) {
                        if (v.target_channel == 0) {
                            // Selection-relative dimmer preset: key 0 applies to every target.
                            preset.values[0] = v.percent;
                            continue;
                        }
                        const auto it = channel_map.find(v.target_channel);
                        if (it == channel_map.end())
                            continue; // unpatched channel: no fixture to land on, do not guess
                        const int fixture = it->second.first;
                        const std::string& attr = it->second.second;
                        if (gma2port::is_dimmer_attribute(attr)) {
                            preset.values[fixture] = v.percent;
                        } else if (!attr.empty()) {
                            // Other dimmer-like names (e.g. DIM2) are distinct explicit attributes;
                            // collapsing them onto the primary master can light the wrong address.
                            preset.attributes[{fixture, attr}] = v.percent;
                        } else {
                            const auto* entry = patch.find(fixture);
                            const auto dimmer = resolve_dimmer(patch, fixture);
                            if (entry && entry->footprint == 1 && dimmer.kind == DimmerKind::Physical && dimmer.offset == 0)
                                preset.values[fixture] = v.percent;
                            // Unknown attributes of a multi-channel fixture are not intensity by default.
                        }
                    }
                    // A targeted preset whose channels were all unpatched is not installed.
                    if (preset.values.empty() && preset.attributes.empty())
                        continue;
                    if (!Programmer::preset_key_valid(static_cast<int>(type),
                                                      static_cast<int>(slot)))
                        continue; // beyond the representable address space: never install under a wrapped key
                    const int key = Programmer::preset_key(static_cast<int>(type),
                                                           static_cast<int>(slot));
                    presets[key] = std::move(preset);
                    const auto label = read_preset_label(
                        container.bytes.data(), container.bytes.size(),
                        static_cast<std::size_t>(p.record.payload_offset),
                        static_cast<std::size_t>(p.record.end_offset));
                    if (!label.empty())
                        labels[key] = label;
                    ++installed;
                }
            }
            return;
        }
        for (const auto& child : n.children)
            walk(child);
    };
    for (const auto& r : tree)
        walk(r);
    if (!presets.empty()) {
        programmer.set_presets(std::move(presets));
        programmer.set_preset_labels(std::move(labels));
    }
    return installed;
}

} // namespace gma2port
