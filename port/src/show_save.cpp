#include "gma2port/show_save.hpp"
#include "gma2port/timecode_store_io.hpp"

#include <climits>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <set>
#include <algorithm>
#include <sstream>

namespace gma2port {
namespace {

std::string fmt_opt(const std::optional<double>& v) {
  if (!v)
    return "-";
  std::ostringstream out;
  out.imbue(std::locale::classic());
  out << std::setprecision(std::numeric_limits<double>::max_digits10) << *v;
  return out.str();
}

bool parse_opt(const std::string& s, std::optional<double>& out) {
  if (s == "-") {
    out.reset();
    return true;
  }
  try {
    std::size_t used = 0;
    const double v = std::stod(s, &used);
    if (used != s.size() || !std::isfinite(v) || v < 0.0)
      return false;
    out = v;
    return true;
  } catch (...) {
    return false;
  }
}

// Numeric field parsers that NEVER throw. `std::stoul("bad")` throws out_of_range/invalid_argument;
// uncaught it aborted the whole process on `Load badnum` (audit R3 P0-D, exit 134). Every record
// field below goes through these and a malformed value becomes a named load error instead.
bool parse_double_field(const std::string& s, double& out) {
  try {
    std::size_t used = 0;
    const double v = std::stod(s, &used);
    if (used != s.size() || !std::isfinite(v))
      return false;
    out = v;
    return true;
  } catch (...) {
    return false;
  }
}

bool parse_int_field(const std::string& s, int& out) {
  try {
    std::size_t used = 0;
    const long long v = std::stoll(s, &used);
    if (used != s.size() || v < INT_MIN || v > INT_MAX)
      return false;
    out = static_cast<int>(v);
    return true;
  } catch (...) {
    return false;
  }
}

bool valid_native_executor_metadata(const SavedShow& s,std::string& error){
  const bool native=s.executor_addressing==ExecutorAddressing::NativePhysical;
  if(native){
    if(s.native_executor_page_span>ExecutorBank::kMaxNativeSlots/ExecutorBank::kPhysicalPageSize||(s.native_executor_page_span==0)!=s.native_executor_pages.empty()){
      error="invalid native executor page span";return false;
    }
    for(const auto& [page,name]:s.native_executor_pages)if(page>=s.native_executor_page_span||name.size()>128||std::any_of(name.begin(),name.end(),[](unsigned char c){return c<32||c==127;})){error="invalid native executor page";return false;}
  }else if(s.native_executor_page_span||!s.native_executor_pages.empty()){error="native executor page records require NativePhysical addressing";return false;}
  const auto max=native?s.native_executor_page_span*ExecutorBank::kPhysicalPageSize:ExecutorBank::kMaxSlots;
  for(const auto& x:s.executors){
    if(x.number<=0||static_cast<std::size_t>(x.number)>max||(native&&!s.native_executor_pages.count(static_cast<std::size_t>(x.number-1)/ExecutorBank::kPhysicalPageSize))){
      error="executor outside verified page";return false;
    }
    if(native){
      const int physical=(x.number-1)%static_cast<int>(ExecutorBank::kPhysicalPageSize)+1;
      if(!((physical>=1&&physical<=30)||(physical>=101&&physical<=130)||(physical>=201&&physical<=220))&&(!x.native_record_present||x.sequence>0)){
        error="executor outside verified physical namespace";return false;
      }
    }
    if(!x.native_record_present&&(x.native_occupied||x.native_target_class||x.native_target_id||x.native_controls_verified)){
      error="native executor metadata without a source record";return false;
    }
    if(x.native_record_present&&((!native&&s.executor_addressing!=ExecutorAddressing::NativeButtons)||(!x.native_occupied&&(x.sequence>0||x.native_target_class!=0||x.native_target_id!=0xffffffffu))||(x.native_occupied&&x.sequence>0&&x.native_target_class!=93))){
      error="inconsistent native executor assignment";return false;
    }
  }
  return true;
}
bool parse_u16_field(const std::string& s, std::uint16_t& out) {
  try {
    std::size_t used = 0;
    const unsigned long long v = std::stoull(s, &used);
    if (used != s.size() || v > 65535ull)
      return false;
    out = static_cast<std::uint16_t>(v);
    return true;
  } catch (...) {
    return false;
  }
}

// Accept the original single-token field and its '-' sentinel, and a quoted string
// (including a literal "-" or embedded spaces/quotes) from newer writers.
bool read_name(std::istream& is, std::string& value) {
  is >> std::ws;
  const bool quoted = is.peek() == '"';
  if (!(is >> std::quoted(value)))
    return false;
  if (!quoted && value == "-")
    value.clear();
  return true;
}

bool parse_u32_field(const std::string& s, std::uint32_t& out) {
  try {
    std::size_t used = 0;
    const auto v = std::stoull(s, &used);
    if (used != s.size() || v > std::numeric_limits<std::uint32_t>::max())
      return false;
    out = static_cast<std::uint32_t>(v);
    return true;
  } catch (...) {
    return false;
  }
}

std::string fold_profile_id(std::string name) {
  for (char& ch : name)
    ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
  return name;
}

bool valid_preset_key(int key) {
  int type=0,slot=0;
  return Programmer::flat_preset_number_valid(key) ||
         (Programmer::preset_address_of(key,type,slot) && slot>0);
}
bool valid_preset_links(const SavedShow& show,std::string& error) {
  for (const auto& cue:show.cues) {
    for (const auto& [key,ref]:cue.preset_links.dimmers) {
      if (!cue.values.count(key) || key<=0 || !valid_preset_key(ref.preset) ||
          ref.source_fixture<0 || !ref.source_attribute.empty()) {
        error="invalid preset dimmer link or missing numeric fallback"; return false;
      }
    }
    for (const auto& [key,ref]:cue.preset_links.attributes) {
      if (!cue.attributes.count(key) || key.first<=0 || key.second.empty() ||
          !valid_preset_key(ref.preset) || ref.source_fixture<0 ||
          ref.source_attribute.empty() || !fixture_semantic_text_ok(ref.source_attribute)) {
        error="invalid preset attribute link or missing numeric fallback"; return false;
      }
    }
  }
  return true;
}

bool validate_saved_profiles(const SavedShow& show, std::string& error) {
  for(int n:show.channel_groups){
    const auto it=show.groups.find(n);
    if(n<=0||it==show.groups.end()||it->second.empty()||
        std::any_of(it->second.begin(),it->second.end(),[](int id){return id<=0||id>512;})){
      error="invalid Channel group";return false;
    }
  }
  std::map<unsigned, int> channel_counts;
  for (const auto& entry : show.patches) if (entry.channel_id) ++channel_counts[entry.channel_id];
  for (const auto& entry : show.patches)
    if (entry.authored_channel_id && (!entry.channel_id ||
        entry.channel_id > static_cast<unsigned>(std::numeric_limits<int>::max()) ||
        channel_counts[entry.channel_id] != 1)) {
      error = "invalid or duplicate authored Channel ID"; return false;
    }
  for (const auto& entry : show.patches)
    if (entry.stage_position && !valid_stage_placement(*entry.stage_position)) {
      error = "invalid stage placement"; return false;
    }
  if (const auto verdict = validate_fixture_profiles(show.fixture_profiles); !verdict.ok) {
    error = verdict.message;
    return false;
  }
  std::map<std::string, const FixtureProfile*> definitions;
  for (const auto& profile : show.fixture_profiles)
    if (!definitions.emplace(fold_profile_id(profile.name), &profile).second) {
      error = "Duplicate embedded fixture profile " + profile.name;
      return false;
    }
  std::map<int, const FixtureProfile*> imported_fixtures;
  std::set<int> patched_ids;
  for (const auto& patch : show.patches) patched_ids.insert(patch.fixture);
  for (const auto& [fixture, type] : show.patch_types)
    if (!patched_ids.count(fixture) || type.empty()) {
      error = "Fixture type record has no corresponding patch or empty type";
      return false;
    }
  std::set<std::string> used;
  for (const auto& patch : show.patches) {
    const auto t = show.patch_types.find(patch.fixture);
    if (t == show.patch_types.end()) continue;
    const auto id = fold_profile_id(t->second);
    const auto embedded = definitions.find(id);
    const auto* registered = find_profile(t->second);
    if (embedded == definitions.end()) {
      if (id.starts_with("XML:") || (registered && registered->imported)) {
        error = "Imported fixture " + std::to_string(patch.fixture) + " is missing its embedded profile: " + t->second;
        return false;
      }
      continue; // existing native/custom/untyped formats keep their previous meaning
    }
    const auto* p = embedded->second;
    if (patch.footprint < p->footprint()) {
      error = "Imported fixture " + std::to_string(patch.fixture) + " footprint is smaller than its declared profile";
      return false;
    }
    imported_fixtures.emplace(patch.fixture, p);
    used.insert(id);
  }
  if (used.size() != definitions.size()) {
    error = "Embedded fixture profile is not referenced by a patched fixture";
    return false;
  }
  for (const auto& [key, name] : show.channel_attributes) {
    static_cast<void>(name);
    if (imported_fixtures.count(key.first)) {
      error = "Imported fixture has a conflicting explicit channel attribute map";
      return false;
    }
  }
  const auto validate_levels = [&](const auto& values, const auto& attrs) {
    for (const auto& [fixture, value] : values) {
      static_cast<void>(value);
      const auto it = imported_fixtures.find(fixture);
      if (it != imported_fixtures.end() && !it->second->has("dim")) {
        error = "Imported fixture " + std::to_string(fixture) + " has intensity but no declared dimmer";
        return false;
      }
    }
    std::set<std::pair<int, std::string>> resolved;
    for (const auto& [key, value] : attrs) {
      static_cast<void>(value);
      const auto it = imported_fixtures.find(key.first);
      if (it == imported_fixtures.end())
        continue;
      const auto canonical = it->second->canonical_attribute(key.second);
      if (canonical.empty() || canonical != key.second || is_dimmer_attribute(canonical) ||
          !resolved.emplace(key.first, canonical).second) {
        error = "Imported fixture " + std::to_string(key.first) +
                " has a noncanonical, undeclared, duplicate or intensity attribute " + key.second;
        return false;
      }
    }
    return true;
  };
  for (const auto& cue : show.cues)
    if (!validate_levels(cue.values, cue.attributes)) return false;
  for (const auto& [number, preset] : show.presets) {
    static_cast<void>(number);
    if (!validate_levels(preset.values, preset.attributes)) return false;
    if(preset.scope!=PresetScope::Legacy){
      int type=0,slot=0;
      if(!Programmer::preset_address_of(number,type,slot)||type>9||slot<=0){
        error="Scoped preset needs standard typed address";return false;
      }
      std::set<int> ids;
      for(const auto& [id,v]:preset.values)ids.insert(id);
      for(const auto& [key,v]:preset.attributes)ids.insert(key.first);
      if(ids.empty()){error="Empty scoped preset";return false;}
      for(int id:ids)if(std::none_of(show.patches.begin(),show.patches.end(),[&](const auto& e){return e.fixture==id;})){
        error="Scoped preset source not patched";return false;
      }
      if(preset.scope==PresetScope::Global){
        if(ids.size()!=1||preset.global_profile.empty()||!fixture_semantic_text_ok(preset.global_profile)){
          error="Global preset requires one source profile";return false;
        }
        const auto it=show.patch_types.find(*ids.begin());
        if(it==show.patch_types.end()||fold_profile_id(it->second)!=fold_profile_id(preset.global_profile)){
          error="Global preset source profile changed";return false;
        }
      }else if(preset.scope!=PresetScope::Selective||!preset.global_profile.empty()){
        error="Invalid scoped preset metadata";return false;
      }
    }else if(!preset.global_profile.empty()){error="Legacy preset has global profile";return false;}
  }
  for (const auto& effect : show.effects)
    for (const int fixture : effect.fixtures) {
      const auto it = imported_fixtures.find(fixture);
      if (it != imported_fixtures.end() && !it->second->has("dim")) {
        error = "Effect " + std::to_string(effect.number) + " targets imported fixture " +
                std::to_string(fixture) + " without a declared dimmer";
        return false;
      }
    }
  return true;
}

bool valid_camera_form_state(const SavedShow& show,std::string& error){
  if(show.camera_profiles){
    if(!show.camera_profiles->active||!show.camera_profiles->profiles.count(show.camera_profiles->active)){
      error="Camera active profile missing";return false;
    }
    std::ostringstream check;
    if(!write_camera_profiles_records(check,*show.camera_profiles,error))return false;
  }
  if(show.forms){
    FormStore checked;auto r=checked.replace(show.forms->objects,show.forms->selected,show.forms->complete);
    if(!r.ok){error=r.message;return false;}
  }
  std::set<int> ids;
  for(const auto& e:show.effects){
    if(e.number<=0||!ids.insert(e.number).second){error="Invalid effect identity";return false;}
    const auto it=show.effect_curves.find(e.number);
    if(e.form=="Custom"&&it==show.effect_curves.end()){error="Custom Effect is missing its exact curve";return false;}
    if(e.form!="Custom"&&!e.form.empty()&&!curve_for_form(e.form)){error="Unknown effect form";return false;}
  }
  for(const auto& [id,curve]:show.effect_curves){
    if(!ids.count(id)||curve.source_form<0||curve.source_form>FormStore::kMaxSlots||!valid_form_curve(curve.curve)){
      error="Invalid or orphan exact Effect curve";return false;
    }
  }
  return true;
}
} // namespace

bool same_show_data(const SavedShow& a, const SavedShow& b) {
  if(a.stage6!=b.stage6)return false;
  if(bool(a.timecodes)!=bool(b.timecodes))return false;
  if(a.timecodes){std::ostringstream x,y;std::string error;if(!write_timecode_store(x,*a.timecodes,error)||!write_timecode_store(y,*b.timecodes,error)||x.str()!=y.str())return false;}
  if(a.camera_profiles!=b.camera_profiles||a.forms!=b.forms||a.effect_curves!=b.effect_curves)return false;
  if(bool(a.selection_pools)!=bool(b.selection_pools))return false;
  if(a.selection_pools){
    std::ostringstream x,y;std::string err;
    if(!write_selection_pools(x,*a.selection_pools,err)||!write_selection_pools(y,*b.selection_pools,err)||x.str()!=y.str())return false;
  }
  if(a.native_executor_page_span!=b.native_executor_page_span||a.native_executor_pages!=b.native_executor_pages)return false;
  if(a.layouts!=b.layouts||a.selected_layout!=b.selected_layout||a.layout_pool_complete!=b.layout_pool_complete)return false;
  if(a.info_notes!=b.info_notes||a.info_notes_complete!=b.info_notes_complete||a.info_known_objects!=b.info_known_objects)return false;
  return a.executor_addressing == b.executor_addressing && a.cues == b.cues && a.effects == b.effects && a.executors == b.executors &&
         a.patches == b.patches && a.patch_types == b.patch_types &&
         a.fixture_profiles == b.fixture_profiles &&
         a.patch_inverted == b.patch_inverted && a.groups == b.groups && a.channel_groups == b.channel_groups &&
         a.group_labels == b.group_labels && a.presets == b.presets &&
         a.preset_labels == b.preset_labels && a.channel_attributes == b.channel_attributes &&
         a.macros == b.macros && a.timers == b.timers;
}

ExecutorBank make_saved_bank(const SavedShow& show) {
  const bool native=show.executor_addressing==ExecutorAddressing::NativePhysical;
  std::vector<Executor> slots;
  if(native&&show.native_executor_page_span<=ExecutorBank::kMaxNativeSlots/ExecutorBank::kPhysicalPageSize){
    slots.resize(show.native_executor_page_span*ExecutorBank::kPhysicalPageSize);
    for(std::size_t i=0;i<slots.size();++i)slots[i].number=static_cast<int>(i+1);
  }
  for (const auto& saved : show.executors) {
    // load_show validates slot numbers; this helper is also used by restore().
    if(saved.number<=0||static_cast<std::size_t>(saved.number)>(native?slots.size():ExecutorBank::kMaxSlots))
      continue;
    const auto i = static_cast<std::size_t>(saved.number - 1);
    while (slots.size() <= i) {
      Executor empty;
      empty.number = static_cast<int>(slots.size() + 1);
      empty.sequence = 0;
      slots.push_back(std::move(empty));
    }
    slots[i] = Executor{saved.number, saved.sequence, saved.label, saved.fader, false, saved.button_function,saved.priority};
    slots[i].native_record_present=saved.native_record_present;slots[i].native_occupied=saved.native_occupied;
    slots[i].native_target_class=saved.native_target_class;slots[i].native_target_id=saved.native_target_id;slots[i].native_controls_verified=saved.native_controls_verified;
  }
  ExecutorBank bank;
  bank.restore_slots(std::move(slots), show.executor_addressing);
  if(native)(void)bank.set_page_labels(show.native_executor_pages);
  if (bank.addressing()==ExecutorAddressing::Physical)
    (void)bank.make_physical_page_available(bank.size() ? (bank.size()-1)/ExecutorBank::kPhysicalPageSize : 0);
  return bank;
}

bool save_show(const std::string& path, const SavedShow& show, std::string& error) {
  if (!validate_saved_profiles(show, error) || !valid_preset_links(show,error)||!valid_native_executor_metadata(show,error)||!valid_camera_form_state(show,error))
    return false;
  LayoutStore checked_layouts;
  if(const auto r=checked_layouts.replace(show.layouts,show.selected_layout,show.layout_pool_complete);!r.ok){error=r.message;return false;}
  for(const auto& cue:show.cues)
    if(cue.command && !cue.command->valid()) {
      error="Cue CMD has an invalid internal target"; return false;
    }
  std::ostringstream camera_form_data;
  if(show.camera_profiles&&!write_camera_profiles_records(camera_form_data,*show.camera_profiles,error))return false;
  if(show.forms&&!write_form_pool_records(camera_form_data,show.forms->objects,show.forms->selected,show.forms->complete,error))return false;
  if(!write_effect_curve_records(camera_form_data,show.effect_curves,error))return false;
  std::ostringstream selection_data;
  if(show.selection_pools&&!write_selection_pools(selection_data,*show.selection_pools,error))return false;
  std::ostringstream timecode_data;if(show.timecodes&&!write_timecode_store(timecode_data,*show.timecodes,error))return false;
  std::ostringstream stage6_data;if(show.stage6&&!write_stage6_show(stage6_data,*show.stage6,error))return false;
  std::ofstream f(path, std::ios::binary | std::ios::trunc);
  if (!f) {
    error = "cannot open " + path + " for writing";
    return false;
  }
  f.imbue(std::locale::classic());
  f << std::setprecision(std::numeric_limits<double>::max_digits10);
  f << "gma2port-show 2\n";
  if (show.executor_addressing == ExecutorAddressing::Physical) f << "executor-addressing physical-v1\n";
  if (show.executor_addressing == ExecutorAddressing::NativeButtons) f << "executor-addressing native-buttons-v1\n";
  if(show.executor_addressing==ExecutorAddressing::NativePhysical){
    f<<"executor-addressing native-physical-v1\n";
    f<<"executor-native-pages "<<show.native_executor_page_span<<'\n';
    for(const auto& [page,name]:show.native_executor_pages)f<<"executor-native-page "<<page+1<<' '<<std::quoted(name)<<'\n';
  }
  for (const auto& c : show.cues) {
    f << "cue " << c.sequence << " " << c.number << " fade=" << fmt_opt(c.timing.fade)
      << " delay=" << fmt_opt(c.timing.delay);
    if (c.timing.out_fade) f << " outfade=" << fmt_opt(c.timing.out_fade);
    if (c.timing.out_delay) f << " outdelay=" << fmt_opt(c.timing.out_delay);
    // Trigger, written only when it is not the default Go. A show that uses no
    // triggers keeps exactly the file it had before this existed.
    if (c.timing.trigger == CueTrigger::Time)
      f << " trigger=time";
    else if (c.timing.trigger == CueTrigger::Follow)
      f << " trigger=follow";
    if (c.timing.trigger_time.has_value())
      f << " trigger_time=" << *c.timing.trigger_time;
    if (c.block)
      f << " block=1";
    f << "\n";
    for (const auto& [fx, pct] : c.values)
      f << "v " << fx << " " << pct << "\n";
    for (const auto& [address, pct] : c.channels)
      f << "ch " << address << " " << pct << "\n";
    // Cue name as its own record, like `glabel` for groups: the `cue` line is
    // whitespace-tokenised, so a label with spaces in it would break the parse.
    if (!c.label.empty())
      f << "clabel " << c.sequence << " " << c.number << " " << c.label << "\n";
    if(c.command) f << "ccmd " << c.command->cue << ' ' << c.command->executor << '\n';
    // Attribute lines use their own record so a colour level can never be mistaken
    // for a dimmer level of the same fixture.
    for (const auto& [key, pct] : c.attributes)
      f << "a " << key.first << " " << key.second << " " << pct << "\n";
    for (const auto& [key,ref]:c.preset_links.dimmers)
      f << "prefv " << key << ' ' << ref.preset << ' ' << ref.source_fixture << '\n';
    for (const auto& [key,ref]:c.preset_links.attributes)
      f << "prefa " << key.first << ' ' << std::quoted(key.second) << ' ' << ref.preset << ' '
        << ref.source_fixture << ' ' << std::quoted(ref.source_attribute) << '\n';
  }
  for (const auto& e : show.effects) {
    f << "effect " << e.number << " " << std::quoted(e.name) << " base=" << e.base
      << " width=" << e.width << " period=" << e.period << " phase=" << e.phase
      << " form=" << (e.form.empty() ? "Lfo" : e.form);
    if(!e.active)f<<" running=0";
    f<<"\n";
    for (int fx : e.fixtures)
      f << "efixture " << fx << "\n";
  }
  for (const auto& x : show.executors) {
    f << "executor " << x.number << " " << std::quoted(x.label)
      << " seq=" << x.sequence << " fader=" << x.fader << " on=" << (x.button_on ? 1 : 0)
      << " button=" << button_function_name(x.button_function);
    if(x.priority!=ExecutorPriority::LegacyMax) f << " priority=" << executor_priority_name(x.priority);
    if(x.native_record_present)f<<" native-record=1 native-occupied="<<int(x.native_occupied)<<" native-class="<<x.native_target_class
      <<" native-id="<<x.native_target_id<<" native-controls="<<int(x.native_controls_verified);
    f << "\n";
  }
  // Persist the precise imported layout rather than relying on a fixture XML
  // being present when the show is reopened on another installation.
  for (const auto& p : show.fixture_profiles) {
    f << "fprofile " << std::quoted(p.name) << ' ' << std::quoted(p.manufacturer)
      << ' ' << std::quoted(p.display_name) << ' ' << std::quoted(p.mode)
      << ' ' << std::quoted(p.source) << "\n";
    const auto write_metadata = [&](const std::string& channel, const FixtureChannelSemantics& semantics) {
      const auto prefix = [&] (const char* record) {
        f << record << ' ' << std::quoted(p.name) << ' ' << std::quoted(channel) << ' ';
      };
      prefix("fchannelmeta");
      f << std::quoted(semantics.feature) << ' ' << std::quoted(semantics.preset) << "\n";
      for (const auto& fn : semantics.functions) {
        prefix("ffunction");
        f << fn.index << ' ' << std::quoted(fn.subattribute) << ' ' << std::quoted(fn.attribute)
          << ' ' << std::quoted(fn.name) << ' ' << std::quoted(fn.feature) << ' ' << std::quoted(fn.preset)
          << ' ' << fn.has_dmx << ' ' << fn.min_dmx_24 << ' ' << fn.max_dmx_24
          << ' ' << fn.has_natural << ' ' << fn.natural_from << ' ' << fn.natural_to
          << ' ' << fn.has_physical << ' ' << fn.physical_from << ' ' << fn.physical_to << "\n";
        for (const auto& set : fn.sets) {
          prefix("fset");
          f << fn.index << ' ' << set.index << ' ' << std::quoted(set.name)
            << ' ' << set.from_dmx << ' ' << set.to_dmx << "\n";
        }
      }
    };
    if (p.virtual_dimmer) {
      f << "fvirtual " << std::quoted(p.name) << ' '
        << (p.virtual_dimmer_default ? std::to_string(*p.virtual_dimmer_default) : "-") << "\n";
      write_metadata("dim",p.virtual_dimmer_semantics);
    }
    for (const auto& slot : p.slots) {
      f << "fslot " << std::quoted(p.name) << ' ' << std::quoted(slot.name) << ' '
        << slot.offset << ' ' << (slot.is_16bit ? 1 : 0) << ' ' << slot.fine_offset << ' '
        << (slot.default_dmx ? std::to_string(*slot.default_dmx) : "-");
      if (slot.ultra_offset >= 0) f << ' ' << slot.ultra_offset;
      f << "\n";
      write_metadata(slot.name,slot.semantics);
    }
  }
  for (const auto& entry : show.patches)
    if (entry.stage_position) {
      const auto& pos = *entry.stage_position;
      f << "stageposition " << entry.fixture << ' ' << pos.x << ' ' << pos.y << ' ' << pos.z
        << ' ' << pos.yaw << ' ' << pos.pitch;
      if(pos.native_xyz) f << " native";
      f << "\n";
    }
  // Patch, one line per fixture. Writing nothing when there is no patch is correct:
  // an absent patch means the identity mapping, and a reader can tell that apart
  // from a truncated file because the header and version are checked first.
  for (const auto& p : show.patches) {
    f << "patch " << p.fixture << " universe=" << p.universe << " address=" << p.address
      << " footprint=" << p.footprint;
    // The type is what makes those channels mean something. Omitting it would save
    // an RGBW as four anonymous channels and reload it as a plain dimmer.
    const auto t = show.patch_types.find(p.fixture);
    if (p.fixture_id != 0)
      f << " fixture_id=" << p.fixture_id;
    if (p.channel_id != 0)
      f << " channel_id=" << p.channel_id;
    if (p.authored_channel_id)
      f << " logical_channel=1";
    // Pan/tilt mirroring travels with the patch entry it belongs to, and only when
    // set, so a normal show keeps the same file it had before this existed.
    const auto inv = show.patch_inverted.find(p.fixture);
    if (inv != show.patch_inverted.end() && inv->second != 0) {
      if ((inv->second & 1) != 0)
        f << " invpan=1";
      if ((inv->second & 2) != 0)
        f << " invtilt=1";
    }
    f << "\n";
    // Type names in real shows have spaces; the original type=word token cut them off.
    if (t != show.patch_types.end() && !t->second.empty())
      f << "ptype " << p.fixture << " " << std::quoted(t->second) << "\n";
    // A fixture's NAME gets its own record for the same reason `clabel` does: the patch line is
    // whitespace-tokenised, so "WALL COLOR 2 R" would parse as three junk tokens and the name would
    // arrive empty. Written after its patch line so a reader assigns it to the row it belongs to.
    if (!p.name.empty())
      f << "fxname " << p.fixture << " " << p.name << "\n";
  }
  // Channel -> attribute links (the show's own attribute names per channel offset). A separate
  // record so the patch line keeps its shape and a name with spaces cannot break it.
  for (const auto& [key, name] : show.channel_attributes) {
    if (name.empty())
      continue;
    f << "cattr " << key.first << " " << key.second << " " << name << "\n";
  }
  // Groups and presets. Both live in the programmer at runtime, which is why they
  // were missed: the save loop only walked the console. They are show data, and
  // omitting them made a reloaded show forget every remembered selection.
  for (const auto& [number, fixtures] : show.groups) {
    f << (show.channel_groups.count(number)?"cgroup ":"group ") << number;
    for (int fx : fixtures)
      f << " " << fx;
    f << "\n";
  }
  // Names are written as their own record so the `group` line keeps its existing
  // shape: an older reader that splits the fixture list must not trip over a name
  // with spaces in it.
  for (const auto& [number, label] : show.group_labels) {
    if (label.empty())
      continue;
    f << "glabel " << number << " " << label << "\n";
  }
  // §A1 preset names, their own record for the same reason as glabel: the `preset` line stays a shape
  // older readers already parse, and a name with spaces cannot trip a list reader.
  for (const auto& [key, label] : show.preset_labels) {
    if (label.empty())
      continue;
    f << "plabel " << Programmer::preset_address_text(key) << " " << label << "\n";
  }
  for (const auto& [number, preset] : show.presets) {
    if (preset.values.empty() && preset.attributes.empty())
      continue; // an empty preset is not a look; do not write a handle onto nothing
    // Typed presets are written as the address a user types ("1.2"); flat ones keep their integer, so
    // files written before typed addresses existed still read back identically.
    int type = 0;
    int slot = 0;
    if (Programmer::preset_address_of(number, type, slot))
      f << "preset " << type << "." << slot << "\n";
    else
      f << "preset " << number << "\n";
    if(preset.scope!=PresetScope::Legacy)
      f << "pscope " << (preset.scope==PresetScope::Selective?"selective":"global") << ' ' << std::quoted(preset.global_profile) << "\n";
    for (const auto& [fx, pct] : preset.values)
      f << "pv " << fx << " " << pct << "\n";
    // Separate records for dimmer and attribute levels, for the same reason cues
    // have `v` and `a`: a colour must never overwrite an intensity.
    for (const auto& [key, pct] : preset.attributes)
      f << "pa " << key.first << " " << key.second << " " << pct << "\n";
  }
  // Programs and user timers are persistent show objects, not a live playback snapshot.
  for (const auto& [number, commands] : show.macros)
    for (const auto& command : commands)
      f << "macro " << number << " " << std::quoted(command) << "\n";
  for (const auto& [number, timer] : show.timers)
    f << "timer " << number << " " << std::quoted(timer.name) << ' '
      << (timer.countdown ? 1 : 0) << ' ' << (timer.when_restarting_reset ? 1 : 0)
      << ' ' << timer.countdown_time << "\n";
  if(!show.layouts.empty()||!show.layout_pool_complete||show.selected_layout){
    f<<"layout-pool "<<show.selected_layout<<' '<<int(show.layout_pool_complete)<<'\n';
    const auto old_precision=f.precision();f<<std::setprecision(std::numeric_limits<double>::max_digits10);
    for(const auto& [id,o]:show.layouts){
      f<<"layout-object "<<id<<' '<<std::quoted(o.name)<<' '<<o.background<<' '<<int(o.marker_visible)
       <<' '<<o.grid_x<<' '<<o.grid_y<<' '<<o.snap_x<<' '<<o.snap_y<<' '<<int(o.snap)
       <<' '<<int(o.completeness)<<' '<<o.unknown_items<<' '<<std::quoted(o.diagnostic)<<' '<<o.elements.size()<<'\n';
      for(const auto& el:o.elements)f<<"layout-element "<<id<<' '<<el.element_id<<' '<<int(el.kind)<<' '<<el.target<<' '<<el.display_id
        <<' '<<el.x<<' '<<el.y<<' '<<el.width<<' '<<el.height<<' '<<std::quoted(el.label)<<' '<<el.fill<<' '<<el.outline<<' '<<el.text_color<<' '<<int(el.show_id)<<'\n';
    }
    f.precision(old_precision);
  }
  if(!show.info_notes_complete)f<<"info-notes-incomplete\n";
  if(show.info_known_objects.size()>100000)return (error="too many decoded Info object references"),false;
  for(const auto& key:show.info_known_objects){if(!key.valid())return (error="invalid known Info object"),false;f<<"info-known "<<info_object_kind_name(key.kind)<<' '<<key.primary<<' '<<key.secondary<<'\n';}
  if(!write_info_notes(f,show.info_notes,error))return false;
  f<<selection_data.str()<<camera_form_data.str()<<timecode_data.str()<<stage6_data.str();
  f.close();
  if (!f) {
    error = "write failed";
    return false;
  }
  return true;
}

bool load_show(const std::string& path, SavedShow& out, std::string& error) {
  std::ifstream f(path, std::ios::binary);
  if (!f) {
    error = "cannot open " + path;
    return false;
  }
  std::string header;
  if (!std::getline(f, header)) {
    error = "empty file";
    return false;
  }
  if (header != "gma2port-show 1" && header != "gma2port-show 2") {
    // A different magic must fail loudly: silently loading a foreign file as an
    // empty show would look like data loss.
    error = "not a gma2port show (header: " + header + ")";
    return false;
  }

  SavedShow result;
  std::string line;
  int line_no = 1;
  std::set<std::pair<int, int>> cue_ids;
  std::set<int> effect_ids, executor_ids, patch_ids;
  bool saw_executor_addressing = false,saw_native_page_span=false;
  bool saw_info_incomplete=false,saw_layout_pool=false;
  CameraProfilesRecords camera_profiles;FormPoolRecords form_pool;EffectCurveRecords effect_curves;
  std::map<int,std::size_t> layout_counts;std::size_t total_layout_elements=0;
  std::map<int,StagePlacement> stage_positions;
  std::set<std::pair<std::string,std::string>> explicit_channel_metadata;
  std::size_t semantic_records = 0;
  const auto find_metadata = [&](const std::string& id, const std::string& name) -> FixtureChannelSemantics* {
    for (auto& profile : result.fixture_profiles)
      if (fold_profile_id(profile.name) == fold_profile_id(id)) {
        if (profile.virtual_dimmer && name == "dim") return &profile.virtual_dimmer_semantics;
        for (auto& slot : profile.slots)
          if (slot.name == name) return &slot.semantics;
      }
    return nullptr;
  };
  std::set<std::pair<std::string, std::string>> legacy_defaults; // pre-default fslot syntax

  SavedCue* cur_cue = nullptr;
  SavedEffect* cur_effect = nullptr;
  // A preset's pv/pa lines follow its `preset` record, so the reader needs to know
  // which one it is filling; an orphan pv is a corrupt file, not a silent drop.
  SavedPreset* cur_preset = nullptr;

  while (std::getline(f, line)) {
    ++line_no;
    if (line.empty())
      continue;
    std::istringstream is(line);
    is.imbue(std::locale::classic());
    std::string kind;
    is >> kind;
    if (kind.empty())
      continue;
    if (kind != "v" && kind != "ch" && kind != "a" && kind != "clabel" && kind!="prefv" && kind!="prefa" && kind!="ccmd")
      cur_cue = nullptr;
    if (kind != "efixture")
      cur_effect = nullptr;
    if (kind != "pv" && kind != "pa" && kind!="pscope")
      cur_preset = nullptr;

    const auto camera_record=camera_profiles.read(line,error);
    if(camera_record==PoolRecordStatus::Rejected)return false;
    if(camera_record==PoolRecordStatus::Accepted)continue;
    const auto form_record=form_pool.read(line,error);
    if(form_record==PoolRecordStatus::Rejected)return false;
    if(form_record==PoolRecordStatus::Accepted)continue;
    const auto effect_record=effect_curves.read(line,error);
    if(effect_record==PoolRecordStatus::Rejected)return false;
    if(effect_record==PoolRecordStatus::Accepted)continue;
    if(kind=="STAGE6_SHOW"){
      if(result.stage6)return (error="duplicate Stage6 show section"),false;
      SavedStage6Show data;if(!read_stage6_show_after_header(f,line,data,error))return false;
      result.stage6=std::move(data);
    }else if(kind=="TIMECODE_STORE"){
      if(result.timecodes)return (error="duplicate Timecode store section"),false;
      TimecodeStore data;if(!read_timecode_store_after_header(f,line,data,error))return false;
      result.timecodes=std::move(data);
    }else if(kind=="selection-pools-v1"){
      if(result.selection_pools)return (error="duplicate selection pool section"),false;
      SavedSelectionPools pools;if(!read_selection_pools_after_header(f,line,pools,error))return false;
      result.selection_pools=std::move(pools);
    }else if(kind=="layout-pool"){
      int complete=0;std::string extra;
      if(saw_layout_pool||!(is>>result.selected_layout>>complete)||(is>>extra)||(complete!=0&&complete!=1)||result.selected_layout<0||result.selected_layout>LayoutStore::kMaxLayouts)return (error="invalid Layout pool record"),false;
      saw_layout_pool=true;result.layout_pool_complete=complete!=0;
    }else if(kind=="layout-object"){
      LayoutObject o;int marker=0,snap=0,completeness=0;std::size_t count=0;std::string extra;
      if(!saw_layout_pool||!(is>>o.number>>std::quoted(o.name)>>o.background>>marker>>o.grid_x>>o.grid_y>>o.snap_x>>o.snap_y>>snap>>completeness>>o.unknown_items>>std::quoted(o.diagnostic)>>count)||(is>>extra)||
         (marker!=0&&marker!=1)||(snap!=0&&snap!=1)||completeness<0||completeness>2||count>LayoutStore::kMaxElements||o.number<1||o.number>LayoutStore::kMaxLayouts||result.layouts.count(o.number))
        return (error="invalid Layout object record"),false;
      o.marker_visible=marker!=0;o.snap=snap!=0;o.completeness=static_cast<LayoutCompleteness>(completeness);
      if(!o.valid()||(o.completeness==LayoutCompleteness::Unavailable&&count!=0))return (error="invalid Layout object fields"),false;
      layout_counts.emplace(o.number,count);result.layouts.emplace(o.number,std::move(o));
    }else if(kind=="layout-element"){
      LayoutElement e;int layout=0,kind_num=0,show_id=0;std::string extra;
      if(!(is>>layout>>e.element_id>>kind_num>>e.target>>e.display_id>>e.x>>e.y>>e.width>>e.height>>std::quoted(e.label)>>e.fill>>e.outline>>e.text_color>>show_id)||(is>>extra)||kind_num<0||kind_num>5||(show_id!=0&&show_id!=1)||!result.layouts.count(layout)||total_layout_elements>=262144)return (error="invalid Layout element record"),false;
      e.kind=static_cast<LayoutElementKind>(kind_num);e.show_id=show_id!=0;
      auto& elements=result.layouts.at(layout).elements;
      if(elements.size()>=layout_counts.at(layout)||!e.valid())return (error="invalid Layout element fields"),false;
      elements.push_back(std::move(e));++total_layout_elements;
    }else if(kind=="info-note"){
      if(!read_info_note_record(line,result.info_notes,error)){
        error="line "+std::to_string(line_no)+": "+error;return false;
      }
    } else if(kind=="info-known"){
      std::string kind_name,extra;InfoObjectKey key;
      if(!(is>>kind_name>>key.primary>>key.secondary)||(is>>extra))return (error="invalid Info-known record"),false;
      auto parsed=info_object_kind_from_name(kind_name);if(!parsed)return (error="invalid Info-known object kind"),false;
      key.kind=*parsed;if(!key.valid()||result.info_known_objects.size()>=100000||!result.info_known_objects.insert(key).second)return (error="invalid or duplicate Info-known object"),false;
    } else if(kind=="info-notes-incomplete"){
      std::string extra;if(saw_info_incomplete||(is>>extra))return (error="invalid Info note source marker"),false;
      saw_info_incomplete=true;result.info_notes_complete=false;
    } else if (kind == "executor-addressing") {
      std::string mode, extra;
      if (saw_executor_addressing || !(is >> mode) || (is >> extra) ||
          (mode != "physical-v1" && mode != "native-buttons-v1" && mode!="native-physical-v1"))
        return (error = "line " + std::to_string(line_no) + ": invalid executor addressing"),false;
      result.executor_addressing = mode == "physical-v1" ? ExecutorAddressing::Physical : mode=="native-physical-v1"?ExecutorAddressing::NativePhysical:ExecutorAddressing::NativeButtons;
      saw_executor_addressing = true;
    }else if(kind=="executor-native-pages"){
      std::size_t span=0;std::string extra;
      if(result.executor_addressing!=ExecutorAddressing::NativePhysical||saw_native_page_span||!(is>>span)||(is>>extra)||span>ExecutorBank::kMaxNativeSlots/ExecutorBank::kPhysicalPageSize)
        return (error="invalid native executor page span"),false;
      result.native_executor_page_span=span;saw_native_page_span=true;
    }else if(kind=="executor-native-page"){
      std::size_t page=0;std::string name,extra;
      if(!result.native_executor_page_span||!(is>>page>>std::quoted(name))||(is>>extra)||page<1||page>result.native_executor_page_span||!result.native_executor_pages.emplace(page-1,std::move(name)).second)
        return (error="invalid or duplicate native executor page record"),false;
    } else if (kind == "cue") {
      SavedCue c;
      std::string fade_tok, delay_tok;
      if (!(is >> c.sequence >> c.number >> fade_tok >> delay_tok)) {
        error = "line " + std::to_string(line_no) + ": bad cue";
        return false;
      }
      if (c.sequence <= 0 || c.number <= 0 ||
          !cue_ids.emplace(c.sequence, c.number).second) {
        error = "line " + std::to_string(line_no) + ": invalid or duplicate cue address";
        return false;
      }
      const auto eqf = fade_tok.find('=');
      const auto eqd = delay_tok.find('=');
      if (eqf == std::string::npos || eqd == std::string::npos ||
          fade_tok.substr(0, eqf) != "fade" || delay_tok.substr(0, eqd) != "delay") {
        error = "line " + std::to_string(line_no) + ": cue needs fade=/delay=";
        return false;
      }
      if (!parse_opt(fade_tok.substr(eqf + 1), c.timing.fade) ||
          !parse_opt(delay_tok.substr(eqd + 1), c.timing.delay)) {
        error = "line " + std::to_string(line_no) + ": bad timing value";
        return false;
      }
      // Optional trailing fields. Read in a loop rather than one token so the order a
      // writer chose does not matter, and unknown words are refused instead of being
      // silently ignored -- a trigger typo must not load as a plain Go cue.
      std::string rest;
      while (is >> rest) {
        if (rest.starts_with("outfade=") || rest.starts_with("outdelay=")) {
          const bool fade=rest.starts_with("outfade=");
          auto& target=fade?c.timing.out_fade:c.timing.out_delay;
          if (target || !parse_opt(rest.substr(fade?8:9),target) || !target || *target<0) {
            error="line "+std::to_string(line_no)+": bad or duplicate out timing"; return false;
          }
        } else if (rest == "block=1") {
          c.block = true;
        } else if (rest == "trigger=time") {
          c.timing.trigger = CueTrigger::Time;
        } else if (rest == "trigger=follow") {
          c.timing.trigger = CueTrigger::Follow;
        } else if (rest.rfind("trigger_time=", 0) == 0) {
          double t = 0.0;
          const std::string v = rest.substr(13);
          if (!parse_double_field(v, t) || t < 0.0) {
            error = "line " + std::to_string(line_no) + ": bad trigger_time";
            return false;
          }
          c.timing.trigger_time = t;
        } else {
          error = "line " + std::to_string(line_no) + ": unexpected cue field " + rest;
          return false;
        }
      }
      result.cues.push_back(c);
      cur_cue = &result.cues.back();
      cur_effect = nullptr;
    } else if(kind=="ccmd") {
      CueGoto action;
      if(!cur_cue || cur_cue->command || !(is>>action.cue>>action.executor) || !action.valid())
        return (error="line "+std::to_string(line_no)+": invalid Cue CMD target"),false;
      is>>std::ws;
      if(!is.eof()) return (error="line "+std::to_string(line_no)+": extra Cue CMD field"),false;
      cur_cue->command=action;
    } else if (kind == "v") {
      if (cur_cue == nullptr) {
        error = "line " + std::to_string(line_no) + ": value outside a cue";
        return false;
      }
      int fx = 0;
      double pct = 0.0;
      if (!(is >> fx >> pct)) {
        error = "line " + std::to_string(line_no) + ": bad value";
        return false;
      }
      if (fx <= 0 || !std::isfinite(pct) || pct < 0.0 || pct > 100.0) {
        error = "line " + std::to_string(line_no) + ": value out of range";
        return false;
      }
      is >> std::ws;
      if (!is.eof() || !cur_cue->values.emplace(fx, pct).second)
        return (error = "line " + std::to_string(line_no) + ": duplicate or extra cue value"), false;
    } else if (kind == "ch") {
      if (cur_cue == nullptr) {
        error = "line " + std::to_string(line_no) + ": raw channel outside a cue";
        return false;
      }
      int address = 0;
      double pct = 0.0;
      if (!(is >> address >> pct)) {
        error = "line " + std::to_string(line_no) + ": bad raw channel";
        return false;
      }
      if (address < 1 || !std::isfinite(pct) || pct < 0.0 || pct > 100.0) {
        error = "line " + std::to_string(line_no) + ": raw channel out of range";
        return false;
      }
      is >> std::ws;
      if (!is.eof() || !cur_cue->channels.emplace(address, pct).second)
        return (error = "line " + std::to_string(line_no) + ": duplicate or extra channel value"), false;
    } else if (kind == "a") {
      if (cur_cue == nullptr) {
        error = "line " + std::to_string(line_no) + ": attribute outside a cue";
        return false;
      }
      int fx = 0;
      std::string attribute;
      double pct = 0.0;
      if (!(is >> fx >> attribute >> pct) || attribute.empty()) {
        error = "line " + std::to_string(line_no) + ": bad attribute";
        return false;
      }
      if (fx <= 0 || !std::isfinite(pct) || pct < 0.0 || pct > 100.0) {
        error = "line " + std::to_string(line_no) + ": attribute out of range";
        return false;
      }
      is >> std::ws;
      if (!is.eof() || !cur_cue->attributes.emplace(std::make_pair(fx, attribute), pct).second)
        return (error = "line " + std::to_string(line_no) + ": duplicate or extra attribute value"), false;
    } else if (kind=="prefv" || kind=="prefa") {
      if (!cur_cue) { error="line "+std::to_string(line_no)+": preset link outside cue"; return false; }
      int target=0;
      std::string attribute;
      PresetLink ref;
      const bool dimmer=kind=="prefv";
      if (!(is>>target) || (!dimmer && !(is>>std::quoted(attribute))) ||
          !(is>>ref.preset>>ref.source_fixture) ||
          (!dimmer && !(is>>std::quoted(ref.source_attribute)))) {
        error="line "+std::to_string(line_no)+": bad preset link"; return false;
      }
      is>>std::ws;
      if (!is.eof()) { error="line "+std::to_string(line_no)+": extra preset link field"; return false; }
      const bool added=dimmer ? cur_cue->preset_links.dimmers.emplace(target,ref).second :
          cur_cue->preset_links.attributes.emplace(std::make_pair(target,attribute),ref).second;
      if (!added) { error="line "+std::to_string(line_no)+": duplicate preset link"; return false; }
    } else if (kind == "effect") {
      SavedEffect e;
      std::string tok;
      if (!(is >> e.number) || !read_name(is, e.name) ||
          e.number <= 0 || !effect_ids.insert(e.number).second)
        return (error = "line " + std::to_string(line_no) + ": bad or duplicate effect"), false;
      std::set<std::string> seen_fields;
      while (is >> tok) {
        const auto eq = tok.find('=');
        if (eq == std::string::npos)
          return (error = "line " + std::to_string(line_no) + ": bad effect field"), false;
        const std::string key = tok.substr(0, eq);
        if (!seen_fields.insert(key).second)
          return (error = "line " + std::to_string(line_no) + ": duplicate effect field"), false;
        const std::string val = tok.substr(eq + 1);
        if (key == "form") {
          // Only the four forms with real curve tables are accepted; an unknown name is a load
          // error, not a silent fallback to another waveform.
          if (val!="Custom" && curve_for_form(val) == nullptr) {
            error = "line " + std::to_string(line_no) + ": unknown effect form";
            return false;
          }
          e.form = val;
        } else if(key=="running"){
          if(val!="0"&&val!="1")return (error="line "+std::to_string(line_no)+": invalid effect running flag"),false;
          e.active=val=="1";
        } else if (key == "base" || key == "width" || key == "period" || key == "phase") {
          double parsed = 0.0;
          if (!parse_double_field(val, parsed)) {
            error = "line " + std::to_string(line_no) + ": bad effect value";
            return false;
          }
          if (key == "base")
            e.base = parsed;
          else if (key == "width")
            e.width = parsed;
          else if (key == "period")
            e.period = parsed;
          else
            e.phase = parsed;
        } else {
          return (error = "line " + std::to_string(line_no) + ": unknown effect field " + key), false;
        }
      }
      if (!(e.period > 0.0)) {
        error = "line " + std::to_string(line_no) + ": effect period must be positive";
        return false;
      }
      result.effects.push_back(e);
      cur_effect = &result.effects.back();
      cur_cue = nullptr;
    } else if (kind == "efixture") {
      int fx = 0;
      if (!(is >> fx) || fx <= 0 || cur_effect == nullptr) {
        error = "line " + std::to_string(line_no) + ": bad efixture";
        return false;
      }
      cur_effect->fixtures.push_back(fx);
    } else if (kind == "executor") {
      SavedExecutor x;
      std::string tok;
      if (!(is >> x.number) || !read_name(is, x.label) || x.number <= 0 ||
          static_cast<std::size_t>(x.number)>(result.executor_addressing==ExecutorAddressing::NativePhysical?ExecutorBank::kMaxNativeSlots:ExecutorBank::kMaxSlots)||!executor_ids.insert(x.number).second)
        return (error = "line " + std::to_string(line_no) + ": bad or duplicate executor"), false;
      std::set<std::string> seen_fields;
      while (is >> tok) {
        const auto eq = tok.find('=');
        if (eq == std::string::npos)
          return (error = "line " + std::to_string(line_no) + ": bad executor field"), false;
        const std::string key = tok.substr(0, eq);
        if (!seen_fields.insert(key).second)
          return (error = "line " + std::to_string(line_no) + ": duplicate executor field"), false;
        const std::string val = tok.substr(eq + 1);
        if (key == "fader") {
          if (!parse_double_field(val, x.fader)) {
            error = "line " + std::to_string(line_no) + ": bad executor fader";
            return false;
          }
        } else if (key == "seq") {
          if (!parse_int_field(val, x.sequence)) {
            error = "line " + std::to_string(line_no) + ": bad executor sequence";
            return false;
          }
        } else if (key == "button") {
          const auto fn = parse_button_function(val);
          if (!fn)
            return (error = "line " + std::to_string(line_no) + ": unknown executor button function"), false;
          x.button_function = *fn;
        } else if(key=="priority") {
          const auto priority=parse_executor_priority(val);
          if(!priority)return (error="line "+std::to_string(line_no)+": unknown executor priority"),false;
          x.priority=*priority;
        }else if(key=="native-record"||key=="native-occupied"||key=="native-controls"){
          if(val!="0"&&val!="1")return (error="invalid native executor flag"),false;
          if(key=="native-record")x.native_record_present=val=="1";
          else if(key=="native-occupied")x.native_occupied=val=="1";else x.native_controls_verified=val=="1";
        }else if(key=="native-class"||key=="native-id"){
          if(!parse_u32_field(val,key=="native-class"?x.native_target_class:x.native_target_id))return (error="invalid native executor object identity"),false;
        } else if (key == "on") {
          if (val != "0" && val != "1")
            return (error = "line " + std::to_string(line_no) + ": bad executor on"), false;
          x.button_on = (val == "1");
        } else {
          return (error = "line " + std::to_string(line_no) + ": unknown executor field " + key), false;
        }
      }
      if (x.sequence < 0 || x.fader < 0.0 || x.fader > 1.0)
        return (error = "line " + std::to_string(line_no) + ": invalid executor setting"), false;
      result.executors.push_back(x);
      cur_cue = nullptr;
      cur_effect = nullptr;
    } else if (kind == "stageposition") {
      int id=0; StagePlacement pos;
      if (!(is >> id >> pos.x >> pos.y >> pos.z >> pos.yaw >> pos.pitch) ||
          id<=0 || !valid_stage_placement(pos) || !stage_positions.emplace(id,pos).second)
        return (error = "invalid or duplicate stage placement"), false;
      is >> std::ws;
      if (!is.eof()) {
        std::string source;
        if(!(is>>source)||source!="native") return (error="invalid stage placement provenance"),false;
        stage_positions.at(id).native_xyz=true;
        is>>std::ws;
        if(!is.eof()) return (error="trailing stage placement data"),false;
      }
    } else if (kind == "patch") {
      PatchEntry p;
      std::string tok;
      if (!(is >> p.fixture) || p.fixture <= 0 || !patch_ids.insert(p.fixture).second)
        return (error = "line " + std::to_string(line_no) + ": bad patch"), false;
      bool have_u = false, have_a = false;
      std::set<std::string> seen_fields;
      while (is >> tok) {
        const auto eq = tok.find('=');
        if (eq == std::string::npos)
          return (error = "line " + std::to_string(line_no) + ": bad patch field"), false;
        const std::string key = tok.substr(0, eq);
        if (!seen_fields.insert(key).second)
          return (error = "line " + std::to_string(line_no) + ": duplicate patch field"), false;
        const std::string val = tok.substr(eq + 1);
        if (key == "universe") {
          if (!parse_u16_field(val, p.universe)) {
            error = "line " + std::to_string(line_no) + ": bad patch universe";
            return false;
          }
          have_u = true;
        } else if (key == "address") {
          if (!parse_u16_field(val, p.address)) {
            error = "line " + std::to_string(line_no) + ": bad patch address";
            return false;
          }
          have_a = true;
        } else if (key == "footprint") {
          if (!parse_u16_field(val, p.footprint)) {
            error = "line " + std::to_string(line_no) + ": bad patch footprint";
            return false;
          }
        } else if (key == "fixture_id" || key == "channel_id") {
          auto& id = key == "fixture_id" ? p.fixture_id : p.channel_id;
          if (!parse_u32_field(val, id))
            return (error = "line " + std::to_string(line_no) + ": bad patch ID"), false;
        } else if (key == "logical_channel") {
          if (val != "1") return (error = "line " + std::to_string(line_no) + ": invalid logical Channel marker"), false;
          p.authored_channel_id = true;
        } else if (key == "type") {
          // Kept in the parallel map, matching how it is stored at runtime.
          result.patch_types[p.fixture] = val;
        } else if (key == "invpan" || key == "invtilt") {
          // Only an explicit 1 sets the bit. Reading anything else as false would
          // silently un-mirror an axis, which is invisible until a mover points the
          // wrong way mid-show.
          if (val != "0" && val != "1")
            return (error = "line " + std::to_string(line_no) + ": bad inversion"), false;
          if (val == "1") {
            unsigned char bits = result.patch_inverted[p.fixture];
            bits = static_cast<unsigned char>(bits | (key == "invpan" ? 1 : 2));
            result.patch_inverted[p.fixture] = bits;
          }
        } else {
          return (error = "line " + std::to_string(line_no) + ": unknown patch field " + key), false;
        }
      }
      // A patch line missing its universe or address is a corrupt record, not a
      // default: guessing here would put a fixture on channels nobody chose.
      if (!have_u || !have_a || p.universe == 0) {
        error = "line " + std::to_string(line_no) + ": patch needs universe and address";
        return false;
      }
      result.patches.push_back(p);
      cur_cue = nullptr;
      cur_effect = nullptr;
    } else if (kind == "fprofile") {
      FixtureProfile p;
      p.imported = true;
      if (!(is >> std::quoted(p.name) >> std::quoted(p.manufacturer) >>
            std::quoted(p.display_name) >> std::quoted(p.mode) >> std::quoted(p.source)) ||
          p.name.empty())
        return (error = "line " + std::to_string(line_no) + ": bad embedded fixture profile"), false;
      is >> std::ws;
      if (!is.eof()) return (error = "trailing embedded fixture profile data"), false;
      if (std::any_of(result.fixture_profiles.begin(), result.fixture_profiles.end(),
          [&](const auto& existing) { return fold_profile_id(existing.name) == fold_profile_id(p.name); }))
        return (error = "duplicate embedded fixture profile"), false;
      result.fixture_profiles.push_back(std::move(p));
      cur_cue = nullptr; cur_effect = nullptr; cur_preset = nullptr;
    } else if (kind == "fvirtual") {
      std::string id, token;
      if (!(is >> std::quoted(id) >> token))
        return (error = "bad embedded virtual dimmer declaration"), false;
      auto it = std::find_if(result.fixture_profiles.begin(), result.fixture_profiles.end(),
          [&](const auto& p) { return fold_profile_id(p.name) == fold_profile_id(id); });
      if (it == result.fixture_profiles.end() || it->virtual_dimmer)
        return (error = "duplicate or orphan virtual dimmer declaration"), false;
      it->virtual_dimmer = true;
      if (token != "-") {
        std::uint32_t value = 0;
        if (!parse_u32_field(token,value) || value > 255)
          return (error = "invalid virtual DIM default count"), false;
        it->virtual_dimmer_default = value;
      }
      is >> std::ws;
      if (!is.eof()) return (error = "trailing virtual dimmer data"), false;
    } else if (kind == "fslot") {
      std::string id;
      AttributeSlot slot;
      int coarse = -1, wide = -1;
      if (!(is >> std::quoted(id) >> std::quoted(slot.name) >> coarse >> wide >> slot.fine_offset) ||
          coarse < 0 || coarse >= 512 || (wide != 0 && wide != 1) ||
          slot.fine_offset < -1 || slot.fine_offset >= 512)
        return (error = "line " + std::to_string(line_no) + ": bad embedded fixture slot"), false;
      slot.offset = static_cast<std::uint16_t>(coarse);
      slot.is_16bit = wide == 1;
      is >> std::ws;
      if (is.eof()) {
        legacy_defaults.emplace(fold_profile_id(id), slot.name);
      } else {
        std::string default_token;
        if (!(is >> default_token))
          return (error = "bad embedded fixture slot default"), false;
        is >> std::ws;
        if (!is.eof()) {
          if (!(is >> slot.ultra_offset) || slot.ultra_offset < 0 || slot.ultra_offset >= 512 ||
              !slot.is_16bit || slot.fine_offset < 0)
            return (error = "bad embedded fixture ultra offset"), false;
          is >> std::ws;
          if (!is.eof()) return (error = "trailing embedded fixture slot data"), false;
        }
        if (default_token != "-") {
          std::uint32_t value = 0;
          if (!parse_u32_field(default_token, value) || value > slot.native_max())
            return (error = "embedded fixture default exceeds declared slot resolution"), false;
          slot.default_dmx = value;
        }
      }
      auto it = std::find_if(result.fixture_profiles.begin(), result.fixture_profiles.end(),
          [&](const auto& p) { return fold_profile_id(p.name) == fold_profile_id(id); });
      if (it == result.fixture_profiles.end())
        return (error = "embedded fixture slot has no profile"), false;
      it->slots.push_back(std::move(slot));
      cur_cue = nullptr; cur_effect = nullptr; cur_preset = nullptr;
    } else if (kind == "fchannelmeta" || kind == "ffunction" || kind == "fset") {
      std::string id, name;
      if (++semantic_records > 524288 || !(is >> std::quoted(id) >> std::quoted(name)))
        return (error = "invalid or excessive fixture metadata records"), false;
      auto* semantics = find_metadata(id, name);
      if (!semantics) return (error = "fixture channel metadata references unknown slot"), false;
      const auto key = std::make_pair(fold_profile_id(id), name);
      if (kind == "fchannelmeta") {
        if (!explicit_channel_metadata.insert(key).second ||
            !(is >> std::quoted(semantics->feature) >> std::quoted(semantics->preset)))
          return (error = "invalid or duplicate fixture channel metadata"), false;
      } else {
        if (!explicit_channel_metadata.count(key))
          return (error = "fixture function/set has no preceding channel metadata"), false;
        auto& functions = semantics->functions;
        if (kind == "ffunction") {
          FixtureChannelFunction fn;
          int dm = 0, natural = 0, physical = 0;
          if (functions.size() >= kMaxFixtureChannelFunctions ||
              !(is >> fn.index >> std::quoted(fn.subattribute) >> std::quoted(fn.attribute)
                >> std::quoted(fn.name) >> std::quoted(fn.feature) >> std::quoted(fn.preset)
                >> dm >> fn.min_dmx_24 >> fn.max_dmx_24
                >> natural >> fn.natural_from >> fn.natural_to
                >> physical >> fn.physical_from >> fn.physical_to) ||
              (dm != 0 && dm != 1) || (natural != 0 && natural != 1) || (physical != 0 && physical != 1) ||
              std::any_of(functions.begin(), functions.end(), [&](const auto& f) { return f.index == fn.index; }))
            return (error = "invalid or duplicate fixture channel function"), false;
          fn.has_dmx = dm != 0; fn.has_natural = natural != 0; fn.has_physical = physical != 0;
          functions.push_back(std::move(fn));
        } else {
          int function = -1;
          FixtureChannelSet cs;
          if (!(is >> function >> cs.index >> std::quoted(cs.name) >> cs.from_dmx >> cs.to_dmx))
            return (error = "invalid fixture channel set"), false;
          auto f = std::find_if(functions.begin(), functions.end(), [&](const auto& fn) { return fn.index == function; });
          if (f == functions.end() || f->sets.size() >= kMaxFixtureChannelSets ||
              std::any_of(f->sets.begin(), f->sets.end(), [&](const auto& set) { return set.index == cs.index; }))
            return (error = "orphan, duplicate or excessive fixture channel sets"), false;
          f->sets.push_back(std::move(cs));
        }
      }
      is >> std::ws;
      if (!is.eof()) return (error = "trailing fixture channel metadata"), false;
    } else if (kind == "ptype") {
      int fixture = 0;
      std::string type;
      if (!(is >> fixture >> std::quoted(type)) || fixture <= 0 || type.empty())
        return (error = "line " + std::to_string(line_no) + ": bad fixture type name"), false;
      is >> std::ws;
      if (!is.eof() || !result.patch_types.emplace(fixture, type).second)
        return (error = "line " + std::to_string(line_no) + ": duplicate or trailing fixture type data"), false;
    } else if (kind == "macro") {
      int number = 0;
      std::string command;
      if (!(is >> number >> std::quoted(command)) || number <= 0 || command.empty())
        return (error = "line " + std::to_string(line_no) + ": bad macro command"), false;
      is >> std::ws;
      if (!is.eof())
        return (error = "line " + std::to_string(line_no) + ": trailing macro data"), false;
      result.macros[number].push_back(std::move(command));
    } else if (kind == "timer") {
      int number = 0, mode = 0, reset = 0;
      SavedTimer timer;
      if (!(is >> number >> std::quoted(timer.name) >> mode >> reset >> timer.countdown_time)
          || number < 2 || number > 9999 || timer.name.empty()
          || (mode != 0 && mode != 1) || (reset != 0 && reset != 1)
          || !std::isfinite(timer.countdown_time) || timer.countdown_time < 0.0
          || timer.countdown_time > 86399.99 || result.timers.count(number))
        return (error = "line " + std::to_string(line_no) + ": bad or duplicate timer"), false;
      is >> std::ws;
      if (!is.eof())
        return (error = "line " + std::to_string(line_no) + ": trailing timer data"), false;
      timer.countdown = mode == 1;
      timer.when_restarting_reset = reset == 1;
      result.timers.emplace(number, std::move(timer));
    } else if (kind == "cattr") {
      int fixture = 0;
      int offset = 0;
      if (!(is >> fixture >> offset)) {
        error = "line " + std::to_string(line_no) + ": bad cattr";
        return false;
      }
      std::string rest;
      std::getline(is, rest);
      if (!rest.empty() && rest.front() == ' ')
        rest.erase(0, 1);
      if (rest.empty()) {
        error = "line " + std::to_string(line_no) + ": cattr needs an attribute name";
        return false;
      }
      result.channel_attributes[{fixture, offset}] = rest;
    } else if (kind == "fxname") {
      // `fxname <fixture> <the rest of the line is the name>`, matching how `clabel` carries a label
      // with spaces: the rest of the line, not a token, because fixture names really are multi-word
      // ("WALL COLOR 2 R").
      int fx = 0;
      if (!(is >> fx)) {
        error = "line " + std::to_string(line_no) + ": bad fixture name";
        return false;
      }
      std::string rest;
      std::getline(is, rest);
      if (!rest.empty() && (rest.front() == ' ' || rest.front() == '\t'))
        rest.erase(rest.begin());
      if (!rest.empty()) {
        std::string name = rest;
        if (!name.empty() && name.back() == '\r')
          name.pop_back();
        // Applied to the entry STORED BY THE READER once the whole file is in, since the name record may
        // precede or follow its patch line depending on how the file was written.
        result.patch_names[fx] = name;
      }
      cur_cue = nullptr;
      cur_effect = nullptr;
    } else if (kind == "clabel") {
      int seq = 0, number = 0;
      if (!(is >> seq >> number)) {
        error = "line " + std::to_string(line_no) + ": bad cue label";
        return false;
      }
      std::string label;
      std::getline(is, label);
      // Same raw-text rule as a group label: the writer always emits one space
      // before the name, so an untrimmed label would load as " look two".
      if (!label.empty() && (label.front() == ' ' || label.front() == '\t'))
        label.erase(label.begin());
      if (!label.empty() && label.back() == '\r')
        label.pop_back();
      bool found = false;
      for (auto& c : result.cues) {
        if (c.sequence == seq && c.number == number) {
          c.label = label;
          found = true;
        }
      }
      // A label for a cue that is not in the file means the file was truncated or
      // hand-edited into an inconsistent state. Refusing beats silently dropping it.
      if (!found) {
        error = "line " + std::to_string(line_no) + ": cue label for missing cue " +
                std::to_string(seq) + "/" + std::to_string(number);
        return false;
      }
    } else if (kind == "plabel") {
      // §A1: a preset name. Written as the ADDRESS a user types ("1.2" or flat "7") for the same
      // reason as `preset`: an internal packed key (1000000000 + ...) is unreadable and changed
      // when the key encoding gained headroom (audit R3 P0-A). Older files that wrote the packed
      // integer still read: a bare number below kTypedPresetBase is flat, and an integer in the old
      // typed range does not exist any more because no flat number can reach the new base.
      std::string token;
      if (!(is >> token)) {
        error = "line " + std::to_string(line_no) + ": bad preset label";
        return false;
      }
      int key = 0;
      const auto dot = token.find('.');
      if (dot != std::string::npos) {
        int type = 0;
        int slot = 0;
        if (!parse_int_field(token.substr(0, dot), type) ||
            !parse_int_field(token.substr(dot + 1), slot) || slot <= 0 ||
            !Programmer::preset_key_valid(type, slot)) {
          error = "line " + std::to_string(line_no) + ": bad preset label address";
          return false;
        }
        key = Programmer::preset_key(type, slot);
      } else {
        if (!parse_int_field(token, key)) {
          error = "line " + std::to_string(line_no) + ": bad preset label number";
          return false;
        }
        if (!Programmer::flat_preset_number_valid(key)) {
          // Older files wrote the internal packed key (`plabel 101002 red`). Accept it only when it
          // decodes to a representable typed address; anything else is refused rather than aliased.
          int t = 0;
          int s2 = 0;
          if (!Programmer::preset_address_of(key, t, s2) ||
              !Programmer::preset_key_valid(t, s2) ||
              Programmer::preset_key(t, s2) != key) {
            error = "line " + std::to_string(line_no) + ": bad preset label number";
            return false;
          }
        }
      }
      std::string label;
      std::getline(is, label);
      if (!label.empty() && (label.front() == ' ' || label.front() == '\t'))
        label.erase(label.begin());
      if (!label.empty() && label.back() == '\r')
        label.pop_back();
      if (!label.empty())
        result.preset_labels[key] = label;
      cur_cue = nullptr;
      cur_effect = nullptr;
    } else if (kind == "glabel") {
      int number = 0;
      if (!(is >> number)) {
        error = "line " + std::to_string(line_no) + ": bad group label";
        return false;
      }
      std::string label;
      std::getline(is, label);
      // The label is written raw, so a leading space from the writer is expected;
      // trimming it is the difference between "back truss" and " back truss".
      if (!label.empty() && (label.front() == ' ' || label.front() == '\t'))
        label.erase(label.begin());
      if (!label.empty() && label.back() == '\r')
        label.pop_back();
      if (!label.empty())
        result.group_labels[number] = label;
      cur_cue = nullptr;
      cur_effect = nullptr;
    } else if (kind == "group" || kind == "cgroup") {
      int number = 0;
      if (!(is >> number)) {
        error = "line " + std::to_string(line_no) + ": bad group";
        return false;
      }
      std::vector<int> fixtures;
      int fx = 0;
      while (is >> fx)
        fixtures.push_back(fx);
      // A group with no fixtures would answer `Group n` with an empty selection,
      // which looks like the group exists and does nothing.
      if (fixtures.empty() || !is.eof() || number <= 0 || result.groups.count(number) ||
          std::any_of(fixtures.begin(), fixtures.end(), [&](int n) { return n <= 0 || (kind=="cgroup"&&n>512); })) {
        error = "line " + std::to_string(line_no) + ": group has no fixtures";
        return false;
      }
      result.groups[number] = std::move(fixtures);
      if(kind=="cgroup")result.channel_groups.insert(number);
      cur_cue = nullptr;
      cur_effect = nullptr;
    } else if (kind == "preset") {
      // The record carries the address a user would type: "1.2" for a typed preset, a bare integer
      // for a flat one. Writing the internal key (101002) would still round-trip, but a saved show is
      // a file a person reads, and an opaque number there is one nobody can check by eye.
      std::string token;
      if (!(is >> token)) {
        error = "line " + std::to_string(line_no) + ": bad preset";
        return false;
      }
      int number = 0;
      const auto dot = token.find('.');
      if (dot != std::string::npos) {
        int type = 0;
        int slot = 0;
        if (!parse_int_field(token.substr(0, dot), type) ||
            !parse_int_field(token.substr(dot + 1), slot)) {
          error = "line " + std::to_string(line_no) + ": bad preset address";
          return false;
        }
        if (slot <= 0) {
          error = "line " + std::to_string(line_no) + ": preset address needs a slot";
          return false;
        }
        if (!Programmer::preset_key_valid(type, slot)) {
          error = "line " + std::to_string(line_no) + ": preset address out of range";
          return false;
        }
        number = Programmer::preset_key(type, slot);
      } else {
        if (!parse_int_field(token, number)) {
          error = "line " + std::to_string(line_no) + ": preset number out of range";
          return false;
        }
        if (!Programmer::flat_preset_number_valid(number)) {
          // Older files wrote the internal packed key for a typed preset. Accept it only when it
          // decodes to a representable typed address and re-packs to the same key.
          int t = 0;
          int s2 = 0;
          if (!Programmer::preset_address_of(number, t, s2) ||
              !Programmer::preset_key_valid(t, s2) ||
              Programmer::preset_key(t, s2) != number) {
            error = "line " + std::to_string(line_no) + ": preset number out of range";
            return false;
          }
        }
      }
      if (result.presets.count(number))
        return (error = "line " + std::to_string(line_no) + ": duplicate preset"), false;
      result.presets[number] = SavedPreset{};
      cur_preset = &result.presets[number];
      cur_cue = nullptr;
      cur_effect = nullptr;
    } else if(kind=="pscope"){
      std::string scope,profile;
      if(!cur_preset||cur_preset->scope!=PresetScope::Legacy||!(is>>scope>>std::quoted(profile))||
          (scope!="selective"&&scope!="global"))
        return (error="line "+std::to_string(line_no)+": bad or duplicate preset scope"),false;
      is>>std::ws;if(!is.eof())return (error="extra preset scope field"),false;
      cur_preset->scope=scope=="selective"?PresetScope::Selective:PresetScope::Global;
      cur_preset->global_profile=std::move(profile);
    } else if (kind == "pv" || kind == "pa") {
      if (cur_preset == nullptr) {
        error = "line " + std::to_string(line_no) + ": " + kind + " outside a preset";
        return false;
      }
      if (kind == "pv") {
        int fx = 0;
        double pct = 0.0;
        // Preset dimmer source 0 is the real selection-relative value;
        // never allow zero in physical patch, cue or attribute targets.
        if (!(is >> fx >> pct) || fx < 0 || !std::isfinite(pct) || pct < 0 || pct > 100) {
          error = "line " + std::to_string(line_no) + ": bad pv";
          return false;
        }
        is >> std::ws;
        if (!is.eof() || !cur_preset->values.emplace(fx, pct).second)
          return (error = "line " + std::to_string(line_no) + ": duplicate or extra preset value"), false;
      } else {
        int fx = 0;
        double pct = 0.0;
        std::string attribute;
        if (!(is >> fx >> attribute >> pct) || fx <= 0 || !std::isfinite(pct) || pct < 0 || pct > 100) {
          error = "line " + std::to_string(line_no) + ": bad pa";
          return false;
        }
        is >> std::ws;
        if (!is.eof() || !cur_preset->attributes.emplace(std::make_pair(fx, attribute), pct).second)
          return (error = "line " + std::to_string(line_no) + ": duplicate or extra preset attribute"), false;
      }
    } else {
      error = "line " + std::to_string(line_no) + ": unknown record " + kind;
      return false;
    }
  }

  for (auto& entry : result.patches)
    if (const auto it = stage_positions.find(entry.fixture); it != stage_positions.end()) {
      entry.stage_position = it->second; stage_positions.erase(it);
    }
  if (!stage_positions.empty()) return (error = "stage placement references unpatched fixture"), false;
  // Names are applied here, after every record is in, so `fxname` may appear before or after its patch
  // line and still land on the right entry.
  for (auto& p : result.patches) {
    const auto it = result.patch_names.find(p.fixture);
    if (it != result.patch_names.end())
      p.name = it->second;
  }
  if (f.bad()) {
    error = "read error in " + path;
    return false;
  }
  // Older imported shows carried only physical slots. If the matching XML is
  // available and its physical map agrees, upgrade absent metadata; explicit
  // new-format empty metadata never silently changes to a different definition.
  for (auto& p : result.fixture_profiles) {
    const auto* registered = find_profile(p.name);
    if (!registered) continue;
    for (auto& slot : p.slots) {
      if (explicit_channel_metadata.count({fold_profile_id(p.name), slot.name})) continue;
      const auto exact = std::find_if(registered->slots.begin(), registered->slots.end(), [&](const auto& s) {
        return s.name == slot.name && s.offset == slot.offset && s.is_16bit == slot.is_16bit &&
               s.fine_offset == slot.fine_offset && s.ultra_offset == slot.ultra_offset;
      });
      if (exact != registered->slots.end()) slot.semantics = exact->semantics;
    }
  }
  // Legacy files did not encode whether a default was present. A registered
  // profile with the same exact layout may supply only those formerly
  // unspecified fields. Newly saved explicit '-' never inherits a default.
  for (auto& profile : result.fixture_profiles)
    if (const auto* registered = find_profile(profile.name); registered && registered->imported)
      for (auto& slot : profile.slots)
        if (legacy_defaults.count({fold_profile_id(profile.name), slot.name})) {
          const auto old = std::find_if(registered->slots.begin(), registered->slots.end(),
              [&](const auto& candidate) {
                return candidate.name == slot.name && candidate.offset == slot.offset &&
                       candidate.is_16bit == slot.is_16bit &&
                       candidate.fine_offset == slot.fine_offset &&
                       candidate.ultra_offset == slot.ultra_offset;
              });
          if (old != registered->slots.end()) slot.default_dmx = old->default_dmx;
        }
  for(const auto& [id,count]:layout_counts)if(result.layouts.at(id).elements.size()!=count)return (error="truncated Layout element collection"),false;
  LayoutStore checked_layouts;
  if(const auto r=checked_layouts.replace(result.layouts,result.selected_layout,result.layout_pool_complete);!r.ok)return (error=r.message),false;
  if(result.executor_addressing==ExecutorAddressing::NativePhysical&&!saw_native_page_span)return (error="missing native executor page span"),false;
  if(!camera_profiles.finish(error)||!form_pool.finish(error)||!effect_curves.finish(error))return false;
  if(camera_profiles.seen)result.camera_profiles=std::move(camera_profiles.data);
  if(form_pool.seen)result.forms=SavedFormPool{std::move(form_pool.objects),form_pool.selected,form_pool.complete};
  result.effect_curves=std::move(effect_curves.objects);
  if (!validate_saved_profiles(result, error) || !valid_preset_links(result,error)||!valid_native_executor_metadata(result,error)||!valid_camera_form_state(result,error))
    return false;
  out = std::move(result);
  return true;
}

SavedShow snapshot(const Console& console, const ExecutorBank& bank) {
  SavedShow s;
  s.camera_profiles=console.snapshot_camera_profiles();s.forms=console.snapshot_form_pool();s.effect_curves=console.snapshot_effect_curves();
  s.selection_pools=console.snapshot_selection_pools();s.timecodes=console.timecode_store();s.stage6=console.stage6().snapshot();
  s.layouts=console.layouts().objects();s.selected_layout=console.layouts().selected();s.layout_pool_complete=console.layouts().pool_complete();
  s.info_notes=console.info_notes();s.info_notes_complete=console.info_notes_complete();s.info_known_objects=console.info_known_objects();
  s.executor_addressing=bank.addressing();
  if(bank.addressing()==ExecutorAddressing::NativePhysical){s.native_executor_page_span=bank.size()/ExecutorBank::kPhysicalPageSize;s.native_executor_pages=bank.page_labels();}
  for (const auto& c : console.cues()) {
    SavedCue sc;
    sc.sequence = c.sequence;
    sc.number = c.number;
    sc.timing = c.timing;
    sc.values = c.values;
    sc.channels = c.channels;
    sc.attributes = c.attributes;
    sc.label = c.label;
    sc.block = c.block;
    sc.command=c.command;
    s.cues.push_back(sc);
  }
  for (const auto& e : console.effects().effects()) {
    SavedEffect se;
    se.number = e.number;
    se.name = e.name;
    se.fixtures = e.fixtures;
    se.base = e.base;
    se.width = e.width;
    se.period = e.period;
    se.phase = e.phase;
    se.form = e.form;se.active=console.effects().active(e.number);
    s.effects.push_back(se);
  }
  for (const auto& x : bank.executors()) {
    if (!bank.has_saved_slot(static_cast<std::size_t>(x.number-1))) continue;
    SavedExecutor sx;
    sx.number = x.number;
    sx.sequence = x.sequence;
    sx.label = x.label;
    sx.fader = bank.authored_fader(static_cast<std::size_t>(x.number - 1));
    sx.button_on = x.button_on;
    sx.button_function = x.button_function;
    sx.priority=x.priority;sx.native_record_present=x.native_record_present;sx.native_occupied=x.native_occupied;sx.native_target_class=x.native_target_class;sx.native_target_id=x.native_target_id;sx.native_controls_verified=x.native_controls_verified;
    s.executors.push_back(sx);
  }
  // Channel -> attribute links travel with the patch.
  s.channel_attributes = console.patch().channel_attributes();
  // The patch is part of the show, not a session setting: without it a reloaded
  // show lights the wrong channels.
  for (const auto& p : console.patch().entries())
    s.patches.push_back(p);
  s.patch_types = console.patch().types();
  std::set<std::string> embedded;
  for (const auto& [fixture, type] : s.patch_types) {
    static_cast<void>(fixture);
    if (const auto* p = find_profile(type); p && p->imported && embedded.insert(fold_profile_id(p->name)).second)
      s.fixture_profiles.push_back(*p);
  }

  // Mirroring belongs to the patch, so it is snapshotted with it.
  for (const auto& p : console.patch().entries()) {
    unsigned char bits = 0;
    if (console.patch().pan_inverted(p.fixture))
      bits = static_cast<unsigned char>(bits | 1);
    if (console.patch().tilt_inverted(p.fixture))
      bits = static_cast<unsigned char>(bits | 2);
    if (bits != 0)
      s.patch_inverted[p.fixture] = bits;
  }
  s.macros = console.macros();
  for (const auto& [number, timer] : console.timers())
    if (number != 1)
      s.timers[number] = SavedTimer{timer.name, timer.countdown,
                                    timer.when_restarting_reset, timer.countdown_time};
  return s;
}

void restore(const SavedShow& show, Console& console, ExecutorBank& bank) {
  std::string error;
  if (!validate_saved_profiles(show, error)||!valid_camera_form_state(show,error)) {
    std::fprintf(stderr, "warning: restore rejected fixture profiles: %s\n", error.c_str());
    return;
  }
  const auto registered = register_fixture_profiles(show.fixture_profiles);
  if (!registered.ok) {
    std::fprintf(stderr, "warning: restore rejected fixture profiles: %s\n", registered.message.c_str());
    return;
  }

  if(const auto r=console.layouts().replace(show.layouts,show.selected_layout,show.layout_pool_complete);!r.ok){std::fprintf(stderr,"warning: restore rejected Layouts: %s\n",r.message.c_str());return;}
  console.restore_info_notes(show.info_notes,show.info_notes_complete,show.info_known_objects);
  console.restore_selection_pools(show.selection_pools.value_or(SavedSelectionPools{SelectionPools::factory(),{},{},{}}));
  if(const auto r=console.restore_camera_forms(show.camera_profiles,show.forms);!r.ok){std::fprintf(stderr,"warning: restore rejected Camera/Form pools: %s\n",r.message.c_str());return;}
  if(const auto r=console.restore_timecode(show.timecodes);!r.ok){std::fprintf(stderr,"warning: restore rejected Timecode: %s\n",r.message.c_str());return;}
  console.restore_effect_curve_provenance(show.effect_curves);
  // Replace, do not merge: a stale leftover patch would silently seize channels
  // the saved show never mentioned.
  console.patch().clear();
  for (const auto& p : show.patches) {
    if (!console.patch().set(p)) {
      // A patch that cannot be honoured (past channel 512) is reported rather than
      // dropped, so the user can see why the rig does not match the file.
      std::fprintf(stderr, "warning: saved patch rejected: %s\n",
                   console.patch().error().c_str());
      continue;
    }
    // Restore the type with the patch. Without this a reloaded RGBW would keep its
    // four channels but lose the colour layout, so its attributes would go dark.
    const auto t = show.patch_types.find(p.fixture);
    if (t != show.patch_types.end())
      console.patch().set_type(p.fixture, t->second);
    // Restore mirroring with the patch. Without this a reloaded show points every
    // inverted mover the wrong way, which looks like a failed patch rather than a
    // lost flag.
    const auto inv = show.patch_inverted.find(p.fixture);
    if (inv != show.patch_inverted.end())
      console.patch().set_inverted_bits(p.fixture, inv->second);
  }
  for (const auto& [key, name] : show.channel_attributes)
    console.patch().set_channel_attribute(key.first, key.second, name);
  // Restore each executor's sequence and level. The sequence was previously skipped
  // as "a property of the loaded show file", but nothing else set it at load time
  // either, so every executor came back on sequence N.
  bank = make_saved_bank(show);
  console.effects().clear();
  for (const auto& se : show.effects) {
    Effect e;
    e.number = se.number;
    e.name = se.name;
    e.fixtures = se.fixtures;
    e.base = se.base;
    e.width = se.width;
    e.period = se.period;
    e.phase = se.phase;
    e.form = se.form.empty() ? "Lfo" : se.form;
    if(const auto it=show.effect_curves.find(e.number);it!=show.effect_curves.end())e.curve=it->second.curve;
    else if(const auto factory=curve_for_form(e.form);factory)e.curve=factory();
    console.effects().add(e);if(!se.active)(void)console.effects().set_active(e.number,false);
  }
  // Cues are restored through the console's own store path so their invariants
  // are applied; a saved cue with no values would be rejected there rather than
  // appearing as an empty cue.
  for (const auto& sc : show.cues) {
    // Cues go in through put_cue, which owns the replace-or-append rule. Going
    // through the Store command would require a programmer holding the values,
    // and the programmer is not what a loaded file is.
    StoredCue c;
    c.sequence = sc.sequence;
    c.number = sc.number;
    c.timing = sc.timing;
    c.values = sc.values;
    c.channels = sc.channels;
    c.attributes = sc.attributes;
    c.preset_links=sc.preset_links;
    resolve_preset_links(c.preset_links,c.values,c.attributes,show.presets);
    c.block = sc.block;
    c.label = sc.label;
    c.command=sc.command;
    console.put_cue(c);
  }
}

} // namespace gma2port
