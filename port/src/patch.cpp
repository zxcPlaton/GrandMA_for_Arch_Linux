#include "gma2port/patch.hpp"
#include "gma2port/fixture_profile.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <charconv>
#include <limits>
#include <set>
#include <utility>

namespace gma2port {

bool valid_stage_placement(const StagePlacement& p) {
  return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z) &&
         std::isfinite(p.yaw) && std::isfinite(p.pitch) &&
         std::abs(p.x)<=10000 && std::abs(p.y)<=10000 && std::abs(p.z)<=10000 &&
         std::abs(p.yaw)<=360 && std::abs(p.pitch)<=180;
}

bool PatchTable::set_stage_position(int fixture,const StagePlacement& position) {
  const auto* old = find(fixture);
  if (!old) { error_ = "StagePosition: fixture is not patched"; return false; }
  if (!valid_stage_placement(position)) { error_ = "StagePosition: invalid placement"; return false; }
  auto entry = *old;
  entry.stage_position = position;
  return set(entry);
}
bool PatchTable::set(const PatchEntry& entry) {
  if (entry.stage_position && !valid_stage_placement(*entry.stage_position)) { error_ = "patch: invalid stage placement"; return false; }
  if (entry.fixture <= 0 || entry.universe == 0) {
    error_ = "patch: fixture and universe must be positive";
    return false;
  }
  if (entry.footprint == 0) {
    error_ = "patch: footprint must be at least 1";
    return false;
  }
  if (entry.address == 0) {
    // Addresses are 1-based on the console; 0 would mean "before the universe".
    error_ = "patch: address starts at 1";
    return false;
  }
  const int last = static_cast<int>(entry.address) + static_cast<int>(entry.footprint) - 1;
  if (last > static_cast<int>(kMaxAddress)) {
    error_ = "patch: fixture " + std::to_string(entry.fixture) + " ends at channel " +
             std::to_string(last) + ", past 512; it would wrap into the wrong universe";
    return false;
  }

  if (entry.authored_channel_id && (entry.channel_id == 0 ||
      entry.channel_id > static_cast<unsigned>(std::numeric_limits<int>::max()))) {
    error_ = "patch: authored Channel ID must be positive and representable";
    return false;
  }
  for (const auto& other : entries_) {
    if (other.fixture != entry.fixture && entry.channel_id &&
        entry.channel_id == other.channel_id &&
        (entry.authored_channel_id || other.authored_channel_id)) {
      error_ = "patch: authored Channel ID already exists";
      return false;
    }
  }

  // Reject an overlap with another fixture in the same universe. A real console
  // refuses this, and allowing it would mean two fixtures fighting over one
  // channel with the result depending on iteration order.
  const int first = static_cast<int>(entry.address);
  for (const auto& other : entries_) {
    if (other.fixture == entry.fixture || other.universe != entry.universe)
      continue;
    const int o_first = static_cast<int>(other.address);
    const int o_last = o_first + static_cast<int>(other.footprint) - 1;
    if (first <= o_last && o_first <= last) {
      error_ = "patch: fixture " + std::to_string(entry.fixture) + " at " +
               std::to_string(first) + "-" + std::to_string(last) + " overlaps fixture " +
               std::to_string(other.fixture) + " at " + std::to_string(o_first) + "-" +
               std::to_string(o_last) + " in universe " + std::to_string(entry.universe);
      return false;
    }
  }

  // Replace the existing entry rather than adding a second one for the same
  // fixture: two patches for one fixture would make the output depend on order.
  const auto it = std::find_if(entries_.begin(), entries_.end(),
                               [&](const PatchEntry& e) { return e.fixture == entry.fixture; });
  if (it != entries_.end())
    *it = entry;
  else
    entries_.push_back(entry);

  std::sort(entries_.begin(), entries_.end(),
            [](const PatchEntry& a, const PatchEntry& b) { return a.fixture < b.fixture; });
  error_.clear();
  return true;
}

PatchBatchResult PatchTable::add_batch(const PatchBatchRequest& request) {
  const auto refuse=[](std::string reason){return PatchBatchResult{false,{},std::move(reason)};};
  constexpr std::uint32_t max_quantity=4096;
  constexpr std::uint64_t max_absolute=static_cast<std::uint64_t>(65535)*kMaxAddress;
  constexpr auto max_id=static_cast<std::uint64_t>(std::numeric_limits<int>::max());
  if(!request.quantity||request.quantity>max_quantity)
    return refuse("Patch wizard: quantity must be 1..4096");
  if(!request.fixture_id&&!request.channel_id && request.fixture_ids.empty() && request.channel_ids.empty())
    return refuse("Patch wizard: at least one nonzero Fixture ID or Channel ID is required");
  const auto valid_ids=[&](std::uint32_t first,const std::vector<std::uint32_t>& ids){
    if(!ids.empty())
      return first==0 && ids.size()==request.quantity &&
          std::all_of(ids.begin(),ids.end(),[&](std::uint32_t id){return id && id<=max_id;});
    return first==0 || static_cast<std::uint64_t>(first)+request.quantity-1<=max_id;
  };
  if(!valid_ids(request.fixture_id,request.fixture_ids)||!valid_ids(request.channel_id,request.channel_ids))
    return refuse("Patch wizard: IDs must fit integer range; explicit lists need Quantity positive IDs");
  const auto* profile=find_profile(request.type);
  if(!profile)return refuse("Patch wizard: unknown fixture type");
  const auto minimum=profile->footprint();
  const auto footprint=request.reserve_footprint.value_or(minimum);
  if(!minimum||!footprint||footprint>kMaxAddress||footprint<minimum||
      (!profile->imported&&footprint!=minimum))
    return refuse("Patch wizard: footprint disagrees with profile");
  if(!request.absolute_address ||
     static_cast<std::uint64_t>(request.absolute_address)+static_cast<std::uint64_t>(request.quantity)*footprint-1>max_absolute)
    return refuse("Patch wizard: absolute DMX address range is invalid");
  if(!request.fixture_id && request.fixture_ids.empty() && (footprint!=1 || profile->offset_of("dim")!=0 ||
        profile->fine_offset_of("dim")>=0 || profile->virtual_dimmer))
    return refuse("Patch wizard: Channel-only fixtures currently require a single physical DIM");
  if(request.name.empty()||request.name.size()>128||
      std::all_of(request.name.begin(),request.name.end(),[](unsigned char c){return std::isspace(c)!=0;}))
    return refuse("Patch wizard: valid name is required");
  for(unsigned char c:request.name)if(c<32 || c==127)return refuse("Patch wizard: invalid control character in name");
  // A space followed by digits is an explicit enumeration seed. Otherwise
  // append a numbered suffix for batches; keep a single fixture's name exact.
  std::string prefix=request.name;
  std::uint32_t start_name=1;
  std::size_t digits=0;
  if(const auto sep=request.name.rfind(' ');sep!=std::string::npos && sep+1<request.name.size()) {
    const auto suffix=request.name.substr(sep+1);
    if(std::all_of(suffix.begin(),suffix.end(),[](unsigned char c){return c>='0'&&c<='9';})){
      const auto result=std::from_chars(suffix.data(),suffix.data()+suffix.size(),start_name);
      if(result.ec!=std::errc{}||static_cast<std::uint64_t>(start_name)+request.quantity-1>std::numeric_limits<std::uint32_t>::max())
        return refuse("Patch wizard: name enumeration overflows");
      prefix=request.name.substr(0,sep);digits=suffix.size();
    }
  }
  std::set<std::uint32_t> fixture_ids,channel_ids;
  std::set<int> internal_ids;
  for(const auto& entry:entries_){
    internal_ids.insert(entry.fixture);
    // Legacy unnamed ID patches used their internal key as public Fixture ID.
    if(entry.fixture_id)fixture_ids.insert(entry.fixture_id);
    else if(!entry.channel_id)fixture_ids.insert(static_cast<std::uint32_t>(entry.fixture));
    if(entry.channel_id)channel_ids.insert(entry.channel_id);
  }
  // PatchTable::set is replace-capable; prove every new key is unused before
  // calling it. All mutations belong to this isolated candidate until success.
  PatchTable candidate=*this;
  std::vector<int> added;
  added.reserve(request.quantity);
  for(std::uint32_t n=0;n<request.quantity;++n){
    const auto fid=!request.fixture_ids.empty()?request.fixture_ids[n]:(request.fixture_id?request.fixture_id+n:0);
    const auto cid=!request.channel_ids.empty()?request.channel_ids[n]:(request.channel_id?request.channel_id+n:0);
    const int internal=static_cast<int>(fid?fid:cid);
    if((fid&&fixture_ids.count(fid))||(cid&&channel_ids.count(cid))||internal_ids.count(internal))
      return refuse("Patch wizard: Fixture ID, Channel ID or internal key already exists");
    const auto absolute=static_cast<std::uint64_t>(request.absolute_address)+static_cast<std::uint64_t>(n)*footprint-1;
    const auto universe=static_cast<std::uint16_t>(absolute/kMaxAddress+1);
    const auto address=static_cast<std::uint16_t>(absolute%kMaxAddress+1);
    if(static_cast<unsigned>(address)+footprint-1>kMaxAddress)
      return refuse("Patch wizard: fixture would cross a universe boundary");
    std::string name=request.name;
    if(request.quantity>1){
      auto suffix=std::to_string(start_name+n);
      if(suffix.size()<digits)suffix.insert(0,digits-suffix.size(),'0');
      name=prefix+" "+suffix;
    }
    if(name.size()>128)return refuse("Patch wizard: enumerated name exceeds length limit");
    PatchEntry entry{internal,universe,address,footprint,std::move(name)};
    entry.fixture_id=fid;
    entry.channel_id=cid;
    entry.authored_channel_id=cid!=0;
    if(!candidate.set(entry))return refuse(candidate.error());
    candidate.set_type(internal,profile->name);
    added.push_back(internal);
    internal_ids.insert(internal);
    if(fid)fixture_ids.insert(fid);
    if(cid)channel_ids.insert(cid);
  }
  *this=std::move(candidate);
  return {true,std::move(added),"Patch wizard: added "+std::to_string(request.quantity)+" fixture(s)"};
}

bool PatchTable::has_authored_channel_ids() const {
  return std::any_of(entries_.begin(), entries_.end(), [](const auto& entry) {
    return entry.authored_channel_id;
  });
}
const PatchEntry* PatchTable::find_authored_channel_id(int id) const {
  if (id <= 0) return nullptr;
  const auto it = std::find_if(entries_.begin(), entries_.end(), [&](const auto& entry) {
    return entry.authored_channel_id && entry.channel_id == static_cast<unsigned>(id);
  });
  return it == entries_.end() ? nullptr : &*it;
}
const PatchEntry* PatchTable::find(int fixture) const {
  const auto it = std::find_if(entries_.begin(), entries_.end(),
                               [&](const PatchEntry& e) { return e.fixture == fixture; });
  return it == entries_.end() ? nullptr : &*it;
}

bool PatchTable::erase(int fixture) {
  const auto it = std::find_if(entries_.begin(), entries_.end(),
                               [&](const PatchEntry& e) { return e.fixture == fixture; });
  if (it == entries_.end())
    return false;
  entries_.erase(it);
  // The type, attribute and inversion records belong to the entry, so they go with it. Leaving them
  // behind would let a re-patch of the same number inherit the previous fixture's type silently,
  // which is how the wrong profile ends up driving a light.
  types_.erase(fixture);
  inverted_.erase(fixture);
  clear_channel_attributes(fixture);
  return true;
}

void PatchTable::set_type(int fixture, std::string type) {
  if (type.empty())
    types_.erase(fixture);
  else
    types_[fixture] = std::move(type);
}

std::string PatchTable::type_of(int fixture) const {
  const auto it = types_.find(fixture);
  return it == types_.end() ? std::string() : it->second;
}

void PatchTable::clear_channel_attributes(int fixture) {
  for (auto it = channel_attributes_.begin(); it != channel_attributes_.end();) {
    if (it->first.first == fixture)
      it = channel_attributes_.erase(it);
    else
      ++it;
  }
}

void PatchTable::set_channel_attribute(int fixture, int offset, std::string name) {
  if (name.empty() || offset < 0)
    return;
  channel_attributes_[std::make_pair(fixture, offset)] = std::move(name);
}

std::string PatchTable::channel_attribute_of(int fixture, int offset) const {
  // An unknown offset is EMPTY, not a fallback name: the Channel Sheet must be able to tell "the show
  // did not resolve this" from "the attribute is called something", and a borrowed neighbour's name
  // would label a channel with someone else's attribute.
  if (offset < 0)
    return std::string();
  const auto it = channel_attributes_.find(std::make_pair(fixture, offset));
  return it == channel_attributes_.end() ? std::string() : it->second;
}

int PatchTable::channel_of_attribute(int fixture, const std::string& attribute) const {
  // Case-folded because the show stores GOBO1 and a user types `Gobo1`. A
  // case-sensitive comparison would find nothing and the level would land on the
  // dimmer instead -- a wrong channel rather than a visible error.
  auto fold = [](std::string s) {
    for (char& c : s)
      c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
  };
  const std::string want = fold(attribute);
  for (int offset = 0; offset < 512; ++offset) {
    const auto it = channel_attributes_.find(std::make_pair(fixture, offset));
    if (it != channel_attributes_.end() && fold(it->second) == want)
      return offset;
  }
  return -1;
}

// Pan/tilt mirroring. Both bits are cleared when neither axis is inverted, so a
// fixture that was once inverted and then fixed leaves no stale entry behind -- the
// kind of leftover that makes a later reader believe an axis is still reversed.
void PatchTable::set_inverted(int fixture, bool pan, bool tilt) {
  unsigned char bits = 0;
  if (pan)
    bits |= 1;
  if (tilt)
    bits |= 2;
  if (bits == 0)
    inverted_.erase(fixture);
  else
    inverted_[fixture] = bits;
}

bool PatchTable::pan_inverted(int fixture) const {
  const auto it = inverted_.find(fixture);
  return it != inverted_.end() && (it->second & 1) != 0;
}

bool PatchTable::tilt_inverted(int fixture) const {
  const auto it = inverted_.find(fixture);
  return it != inverted_.end() && (it->second & 2) != 0;
}

// Packed form, used by the show file. Kept here so the bit meanings are defined in
// exactly one place: a file reader that re-derives them is how the writer and the
// reader end up disagreeing about which bit is which axis.
void PatchTable::set_inverted_bits(int fixture, unsigned char bits) {
  set_inverted(fixture, (bits & 1) != 0, (bits & 2) != 0);
}

std::uint16_t PatchTable::max_universe() const {
  std::uint16_t u = 0;
  for (const auto& e : entries_)
    u = std::max(u, e.universe);
  return u;
}

bool is_dimmer_attribute(std::string name) {
  for (char& c : name)
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return name == "dim" || name == "dimmer";
}

bool imported_mapping_valid(const PatchTable& patch, int fixture) {
  const auto* entry = patch.find(fixture);
  const auto* profile = find_profile(patch.type_of(fixture));
  if (!entry || !profile || !profile->imported)
    return false;
  const auto& attrs = patch.channel_attributes();
  const auto it = attrs.lower_bound({fixture, 0});
  // Imported profiles define complete *known* routing, including fine offsets.
  // Never combine them with a second explicit map of unknown provenance.
  return entry->footprint >= profile->footprint() &&
         (it == attrs.end() || it->first.first != fixture);
}

std::optional<double> imported_default_percent(const PatchTable& patch, int fixture,
                                                const std::string& attribute) {
  if (!imported_mapping_valid(patch, fixture)) return std::nullopt;
  const auto* profile = find_profile(patch.type_of(fixture));
  return profile->default_percent(attribute);
}

std::string validate_imported_levels(const PatchTable& patch,
    const std::map<int, double>& values, const AttributeLevels& attributes) {
  for (const auto& [fixture, level] : values) {
    static_cast<void>(level);
    const auto* profile = find_profile(patch.type_of(fixture));
    if (profile && profile->imported &&
        resolve_dimmer(patch, fixture).kind == DimmerKind::Unavailable)
      return "Imported fixture " + std::to_string(fixture) + ": no usable dimmer";
  }
  for (const auto& [key, level] : attributes) {
    static_cast<void>(level);
    const auto* profile = find_profile(patch.type_of(key.first));
    if (!profile || !profile->imported) continue;
    const auto name = profile->canonical_attribute(key.second);
    if (!imported_mapping_valid(patch, key.first) || name.empty() || name != key.second ||
        is_dimmer_attribute(name))
      return "Imported fixture " + std::to_string(key.first) +
             ": noncanonical, undeclared or intensity attribute " + key.second;
  }
  return {};
}

DimmerMapping resolve_dimmer(const PatchTable& patch, int fixture) {
  const auto* entry = patch.find(fixture);
  if (!entry)
    return {};
  const auto type = patch.type_of(fixture);
  const auto* profile = find_profile(type);
  if (profile && profile->imported) {
    if (!imported_mapping_valid(patch, fixture))
      return {};
    const int off = profile->offset_of("dim");
    return off >= 0 ? DimmerMapping{DimmerKind::Physical, off, profile->fine_offset_of("dim"), profile->ultra_offset_of("dim")}
                    : profile->virtual_dimmer ? DimmerMapping{DimmerKind::Virtual,-1}
                                              : DimmerMapping{};
  }
  int explicit_offset = -1;
  const auto& attrs = patch.channel_attributes();
  for (auto it = attrs.lower_bound({fixture, 0});
       it != attrs.end() && it->first.first == fixture; ++it) {
    const auto& [key, name] = *it;
    if (!is_dimmer_attribute(name))
      continue;
    // Multiple or invalid intensity offsets are ambiguous, not permission to
    // choose the first or fall back to a potentially unrelated channel.
    if (explicit_offset >= 0 || key.second < 0 || key.second >= entry->footprint)
      return {};
    explicit_offset = key.second;
  }
  if (explicit_offset >= 0)
    return {DimmerKind::Physical, explicit_offset};
  if (profile) {
    const int off = profile->offset_of("dim");
    if (off < 0) {
      if (profile->virtual_dimmer && profile->footprint() <= entry->footprint)
        return {DimmerKind::Virtual, -1};
      return {};
    }
    if (off < entry->footprint && patch.channel_attribute_of(fixture, off).empty())
      return {DimmerKind::Physical, off};
    return {};
  }
  // An authored anonymous one-channel patch is the port's plain dimmer.
  // Unknown/custom types and multi-channel patches need an explicit map.
  if (type.empty() && entry->footprint == 1 && patch.channel_attribute_of(fixture, 0).empty())
    return {DimmerKind::Physical, 0};
  return {};
}

std::vector<std::uint8_t> percent_to_dmx_patched(const std::map<int, double>& values,
                                                const PatchTable& patch,
                                                std::uint16_t universe,
                                                const AttributeLevels& attributes) {
  std::vector<std::uint8_t> frame(512, 0);
  auto write = [&frame](std::size_t idx, double percent) {
    if (idx >= frame.size())
      return;
    frame[idx] = static_cast<std::uint8_t>(
        std::lround(std::clamp(percent, 0.0, 100.0) * 255.0 / 100.0));
  };

  // Validate all bytes before writing any; a malformed wide mapping must never
  // partially update a neighbouring physical channel.
  const auto write_packed = [&frame](const PatchEntry& entry, int off, int fine, int ultra,
                                     std::uint32_t raw) {
    if (entry.address == 0 || off < 0 || off >= entry.footprint || fine < -1 || ultra < -1 ||
        fine >= entry.footprint || ultra >= entry.footprint ||
        (fine >= 0 && fine == off) || (ultra >= 0 && (fine < 0 || ultra == off || ultra == fine)))
      return;
    const auto base = static_cast<std::size_t>(entry.address - 1);
    const auto ci = base + static_cast<std::size_t>(off);
    const auto max = ultra >= 0 ? 16777215u : fine >= 0 ? 65535u : 255u;
    if (raw > max || ci >= frame.size() ||
        (fine >= 0 && base + static_cast<std::size_t>(fine) >= frame.size()) ||
        (ultra >= 0 && base + static_cast<std::size_t>(ultra) >= frame.size())) return;
    frame[ci] = static_cast<std::uint8_t>(raw >> (ultra >= 0 ? 16 : fine >= 0 ? 8 : 0));
    if (fine >= 0) frame[base + static_cast<std::size_t>(fine)] = static_cast<std::uint8_t>(raw >> (ultra >= 0 ? 8 : 0));
    if (ultra >= 0) frame[base + static_cast<std::size_t>(ultra)] = static_cast<std::uint8_t>(raw);
  };
  const auto write_slot = [&write_packed](const PatchEntry& entry, int off, int fine, int ultra,
                                         double percent) {
    if (!std::isfinite(percent)) return;
    const auto max = ultra >= 0 ? 16777215u : fine >= 0 ? 65535u : 255u;
    const auto raw = static_cast<std::uint32_t>(std::lround(std::clamp(percent, 0.0, 100.0) * max / 100.0));
    write_packed(entry, off, fine, ultra, raw);
  };

  // Imported explicit virtual dim controls every declared additive RGB slot
  // once, at the physical output boundary. No physical DIM address is invented.
  const auto virtual_scale = [&](const FixtureProfile& profile, int fixture) {
    if (!profile.virtual_dimmer) return 1.0;
    const auto it = values.find(fixture);
    const double dim = it == values.end() ? profile.default_percent("dim").value_or(0.0) : it->second;
    return std::isfinite(dim) ? std::clamp(dim,0.0,100.0) / 100.0 : 0.0;
  };

  // Profile defaults are the bottom output layer, not a contributor to HTP.
  // Initialize only declared physical slots. Explicit programmer/cue levels
  // (including zero) and raw DMX overlays subsequently replace these bytes.
  for (const auto& entry : patch.entries()) {
    if (entry.universe != universe || !imported_mapping_valid(patch, entry.fixture))
      continue;
    const auto* profile = find_profile(patch.type_of(entry.fixture));
    for (const auto& slot : profile->slots) {
      if (!slot.default_dmx) continue;
      if (*slot.default_dmx > slot.native_max()) continue;
      auto raw = *slot.default_dmx;
      if (profile->virtual_dimmer) raw = static_cast<std::uint32_t>(std::lround(static_cast<double>(raw) * virtual_scale(*profile,entry.fixture)));
      if ((profile->canonical_attribute("pan") == slot.name && patch.pan_inverted(entry.fixture)) ||
          (profile->canonical_attribute("tilt") == slot.name && patch.tilt_inverted(entry.fixture)))
        raw = slot.native_max() - raw;
      write_packed(entry, static_cast<int>(slot.offset), profile->fine_offset_of(slot.name),
                   slot.ultra_offset, raw);
    }
  }

  for (const auto& [fixture, percent] : values) {
    const PatchEntry* e = patch.find(fixture);
    // Unpatched fixtures are skipped. Placing them at a guessed address would
    // silently drive real hardware someone did not aim at.
    if (e == nullptr || e->universe != universe)
      continue;
    const auto dimmer = resolve_dimmer(patch, fixture);
    if (dimmer.kind == DimmerKind::Physical)
      write_slot(*e, dimmer.offset, dimmer.fine_offset, dimmer.ultra_offset, percent);
    // Virtual dimmer is applied to supported colour attributes below; an
    // unavailable dimmer writes nothing rather than guessing offset zero.
  }

  // Pan/tilt mirroring happens at the last possible moment, so the stored value stays
  // what the operator typed while the wire carries the mirrored one. Mirroring the
  // percent earlier would make a later save record the inverted number, and then
  // un-inverting would double the error instead of fixing it.
  //
  // A lambda because BOTH attribute paths below need it. It used to live only inside the
  // profile path, and a show-loaded fixture carries no type name (measured: type_of is
  // empty for every show fixture), so every fixture of an actual show took the
  // channel_of_attribute path and returned before reaching the mirror. `Invert Pan`
  // answered ok, stored the flag, and moved not one channel -- a no-op reporting success.
  auto mirrored = [&patch](int fixture, const std::string& attribute, double level) -> double {
    if ((attribute == "pan" && patch.pan_inverted(fixture)) ||
        (attribute == "tilt" && patch.tilt_inverted(fixture))) {
      return 100.0 - level;
    }
    return level;
  };

  // Attribute levels land on their own offsets. This is the part that was
  // missing: without it a 4-channel RGBW fixture could only ever light its first
  // channel, so every colour command produced the same single-channel result.
  for (const auto& [key, percent] : attributes) {
    const auto& [fixture, attribute] = key;
    const PatchEntry* e = patch.find(fixture);
    if (e == nullptr || e->universe != universe)
      continue;
    // The show's own channel -> attribute map wins over any built-in profile.
    //
    // This is the difference between a port that describes one rig and one that
    // describes the theatre in front of it: a show-loaded fixture carries no type
    // name (measured: type_of is empty for every show fixture), so before this the
    // attribute loop skipped them all and `At Gobo1 50` reached no channel at all.
    // Now the offset comes from the file's own attribute index.
    const auto* profile = find_profile(patch.type_of(fixture));
    if (profile && profile->imported) {
      // Only authored canonical non-dimmer keys may reach the renderer. UI aliases
      // have already been normalized and intensity lives in the values map.
      if (!imported_mapping_valid(patch, fixture))
        continue;
      const auto attr = profile->canonical_attribute(attribute);
      if (attr.empty() || attr != attribute || is_dimmer_attribute(attr))
        continue;
      const double level = mirrored(fixture, attr, percent) * virtual_scale(*profile,fixture);
      write_slot(*e, profile->offset_of(attr), profile->fine_offset_of(attr), profile->ultra_offset_of(attr), level);
      continue;
    }
    const auto dimmer = resolve_dimmer(patch, fixture);
    if (is_dimmer_attribute(attribute)) {
      if (dimmer.kind == DimmerKind::Physical)
        write_slot(*e, dimmer.offset, dimmer.fine_offset, dimmer.ultra_offset, percent);
      continue;
    }
    const auto level_for = [&] {
      if (dimmer.kind != DimmerKind::Virtual || !profile || profile->offset_of(attribute) < 0)
        return percent;
      const auto v = values.find(fixture);
      const double master = v == values.end() ? 100.0 : v->second;
      return percent * std::clamp(master, 0.0, 100.0) / 100.0;
    };
    const int show_off = patch.channel_of_attribute(fixture, attribute);
    if (show_off >= 0) {
      if (show_off < static_cast<int>(e->footprint)) {
        const std::size_t addr = static_cast<std::size_t>(e->address - 1 + show_off);
        write(addr, mirrored(fixture, attribute, level_for()));
      }
      continue; // invalid explicit offset is not a license to guess a fallback
    }
    if (!profile)
      continue;
    const int off = profile->offset_of(attribute);
    if (off < 0 || off >= static_cast<int>(e->footprint) ||
        !patch.channel_attribute_of(fixture, off).empty())
      continue;
    double level = level_for();
    const int fine_off = profile->fine_offset_of(attribute);
    const int ultra_off = profile->ultra_offset_of(attribute);
    level = mirrored(fixture, attribute, level);
    if ((fine_off >= 0 && (fine_off >= e->footprint || !patch.channel_attribute_of(fixture, fine_off).empty())) ||
        (ultra_off >= 0 && (ultra_off >= e->footprint || !patch.channel_attribute_of(fixture, ultra_off).empty())))
      continue;
    write_slot(*e, off, fine_off, ultra_off, level);
  }
  return frame;
}

void apply_raw_channels(std::vector<std::uint8_t>& frame,
                        const std::map<int, double>& channels) {
  for (const auto& [channel, percent] : channels) {
    // 1-based on the console; 0 would mean "before channel 1".
    if (channel < 1)
      continue;
    const std::size_t idx = static_cast<std::size_t>(channel) - 1;
    if (idx >= frame.size())
      continue;
    const double clamped = std::clamp(percent, 0.0, 100.0);
    frame[idx] = static_cast<std::uint8_t>(std::lround(clamped * 255.0 / 100.0));
  }
}

} // namespace gma2port
