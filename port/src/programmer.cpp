#include "gma2port/programmer.hpp"

#include <algorithm>
#include <cstdio>
#include <set>

namespace gma2port {

namespace {

std::string percent_text(double v) {
  char buf[32];
  std::snprintf(buf, sizeof buf, "%.1f", v);
  return std::string(buf);
}

std::string join_numbers(const std::vector<int>& nums, std::size_t limit) {
  std::string out;
  for (std::size_t i = 0; i < nums.size() && i < limit; ++i) {
    if (i != 0)
      out += ", ";
    out += std::to_string(nums[i]);
  }
  if (nums.size() > limit)
    out += ", ...";
  return out;
}

} // namespace

namespace {
template<class Map> Map active_over_inactive(const Map& active,const Map& inactive) {
  Map result=inactive;
  for (const auto& [key,value] : active) result[key]=value;
  return result;
}
}

std::map<int,double> Programmer::output_values() const {
  return active_over_inactive(values_,released_);
}
std::map<int,double> Programmer::output_channels() const {
  return active_over_inactive(channels_,released_channels_);
}
AttributeLevels Programmer::output_attributes() const {
  return active_over_inactive(attributes_,released_attributes_);
}

std::vector<ProgrammerValue> Programmer::values() const {
  std::vector<ProgrammerValue> out;
  const auto append = [&](const auto& map, bool fixture) {
    for (const auto& [number,percent] : map)
      out.push_back({number,percent,percent<=0.0,fixture,{}});
  };
  append(output_values(),true);
  append(output_channels(),false);
  for (const auto& [key,percent] : output_attributes())
    out.push_back({key.first,percent,percent<=0.0,true,key.second});
  return out;
}

// Which map a command edits. Fixtures and channels are separate namespaces:
// `Fixture 10 At 50` must not change channel 10, and before this existed it did,
// silently, because both wrote key 10 into one map.
std::map<int, double>& Programmer::edit_map(ObjectKind kind) {
  return kind == ObjectKind::Channel ? channels_ : values_;
}

const std::map<int, double>& Programmer::edit_map(ObjectKind kind) const {
  return kind == ObjectKind::Channel ? channels_ : values_;
}

std::size_t Programmer::store_group(int number) {
  // Capture the ordered current selection and its namespace.
  // Storing an empty group would be a handle onto nothing, which the console
  // refuses too, so the caller checks the count.
  if (number<=0 || selection_.empty() ||
      (selection_kind_!=ObjectKind::Fixture && selection_kind_!=ObjectKind::Channel))
    return 0;
  if (std::any_of(selection_.begin(),selection_.end(),[&](int n){
        return n<=0 || (selection_kind_==ObjectKind::Channel && n>512);
      })) return 0;
  groups_[number] = selection_;
  if(selection_kind_==ObjectKind::Channel)channel_groups_.insert(number);
  else channel_groups_.erase(number);
  return selection_.size();
}

std::size_t Programmer::store_preset(int number) {
  Preset p;
  p.values = values_;
  p.attributes = attributes_;
  const std::size_t n = p.values.size() + p.attributes.size();
  // Storing an empty preset would be a handle onto nothing; the caller refuses it. A flat number at
  // or above kTypedPresetBase would alias a typed address, so it is refused too.
  if (!flat_preset_number_valid(number)) return 0;
  if (n > 0) presets_[number] = std::move(p);
  refresh_preset_links();
  return n;
}

bool Programmer::preset_key_valid(int type, int slot) {
  return type >= 0 && type <= kMaxType && slot >= 0 && slot < kSlotStride;
}

int Programmer::preset_key(int type, int slot) {
  // A grandMA preset address is <type>.<slot>, e.g. 4.1 = Color 1. It has to survive as one map key,
  // so the two numbers are packed rather than concatenated as digits: 5.1 and 5.10 must not collide
  // with 51, and a slot above 9 must not run into the type. Callers validate with preset_key_valid()
  // BEFORE mutating; an out-of-range pair returns a key below the base so it is never mistaken for a
  // typed address (the old code returned kTypedPresetBase for negative input, i.e. legal typed 0.0).
  if (!preset_key_valid(type, slot))
    return -1;
  return kTypedPresetBase + type * kSlotStride + slot;
}

bool Programmer::preset_address_of(int key, int& type, int& slot) {
  if (key < kTypedPresetBase)
    return false;
  const int packed = key - kTypedPresetBase;
  type = packed / kSlotStride;
  slot = packed % kSlotStride;
  return true;
}

bool Programmer::flat_preset_number_valid(int number) {
  return number >= 0 && number < kTypedPresetBase;
}

std::string Programmer::preset_address_text(int key) {
  int type = 0;
  int slot = 0;
  if (preset_address_of(key, type, slot))
    return std::to_string(type) + "." + std::to_string(slot);
  return std::to_string(key);
}

std::size_t Programmer::store_preset_at(int type, int slot) {
  Preset p;
  p.values = values_;
  p.attributes = attributes_;
  const std::size_t n = p.values.size() + p.attributes.size();
  if (!preset_key_valid(type, slot)) return 0;
  if (n > 0) presets_[preset_key(type, slot)] = std::move(p);
  refresh_preset_links();
  return n;
}

namespace {
bool scoped_attribute(int type,const FixtureProfile& profile,const std::string& attr){
  if(type==0)return true;
  if(type==1)return false; // intensity levels are separate
  for(const auto& slot:profile.slots)if(slot.name==attr){
    std::string category=slot.semantics.preset;
    if(!category.empty()){
      for(char& c:category)c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
      static const char* names[]={"all","dimmer","position","gobo","color","beam","focus","control","shapers","video"};
      return category==names[type];
    }
    // Known canonical primary attributes are supported without a metadata
    // declaration; opaque or ambiguous attributes are never classified by guess.
    if(type==2)return attr=="pan"||attr=="tilt";
    if(type==3)return attr=="gobo"||attr=="gobo1"||attr=="gobo2";
    if(type==4)return attr=="red"||attr=="green"||attr=="blue"||attr=="white"||
      attr=="cyan"||attr=="magenta"||attr=="yellow"||attr=="colorrgb1"||attr=="colorrgb2"||attr=="colorrgb3";
    if(type==5)return attr=="iris"||attr=="frost"||attr=="prism"||attr=="shutter";
    if(type==6)return attr=="zoom"||attr=="focus";
    return false;
  }
  return false;
}
const FixtureProfile* scope_profile(const PatchTable& patch,int fixture){
  const auto* entry=patch.find(fixture);
  const auto* p=find_profile(patch.type_of(fixture));
  if(!entry||!p||entry->footprint<p->footprint())return nullptr;
  if(p->imported&&!imported_mapping_valid(patch,fixture))return nullptr;
  if(!p->imported){
    auto it=patch.channel_attributes().lower_bound({fixture,0});
    if(it!=patch.channel_attributes().end()&&it->first.first==fixture)return nullptr;
  }
  return p;
}
bool preset_source(const Programmer::Preset& p,int id){
  if(p.values.count(id))return true;
  auto it=p.attributes.lower_bound({id,{}});
  return it!=p.attributes.end()&&it->first.first==id;
}
}
Programmer::Result Programmer::store_scoped_preset(int type,int slot,PresetScope scope,const PatchTable& patch){
  if(type<0||type>9||slot<=0||!preset_key_valid(type,slot)||scope==PresetScope::Legacy)
    return {false,"Invalid explicit preset scope or address"};
  if(selection_kind()!=ObjectKind::Fixture||selection_.empty())return {false,"Select fixtures first"};
  Preset stored;stored.scope=scope;
  std::set<int> sources;
  for(int id:selection_){
    const auto* profile=scope_profile(patch,id);
    if(!profile)return {false,"Preset: requires a declared unambiguous fixture profile"};
    if(type==0||type==1)if(auto v=values_.find(id);v!=values_.end()){
      if(resolve_dimmer(patch,id).kind==DimmerKind::Unavailable)return {false,"No usable dimmer"};
      stored.values.emplace(*v);sources.insert(id);
    }
    for(auto it=attributes_.lower_bound({id,{}});it!=attributes_.end()&&it->first.first==id;++it){
      if(scoped_attribute(type,*profile,it->first.second)){
        if(profile->canonical_attribute(it->first.second)!=it->first.second)
          return {false,"Preset: noncanonical or unsupported stored attribute"};
        stored.attributes.emplace(*it);sources.insert(id);
      }
    }
  }
  if(sources.empty())return {false,"No eligible active values for this preset type"};
  if(scope==PresetScope::Global){
    if(sources.size()!=1)return {false,"Global requires exactly one fixture with active values"};
    stored.global_profile=scope_profile(patch,*sources.begin())->name;
  }
  const int key=preset_key(type,slot);
  const auto existing=presets_.find(key);
  // Overwriting an earlier scope can change the meaning of authored linked
  // cues. Until re-binding is implemented, insist on an empty scoped slot.
  if(existing!=presets_.end())return {false,"Explicit scoped Store requires an empty slot; Update the original values"};
  const auto count=stored.values.size()+stored.attributes.size();
  presets_.emplace(key,std::move(stored));refresh_preset_links();
  return {true,"Stored "+std::string(scope==PresetScope::Global?"Global":"Selective")+" Preset "+preset_address_text(key)+" ("+std::to_string(count)+" values)"};
}
std::vector<int> Programmer::preset_eligible(int key,const PatchTable& patch) const{
  std::vector<int> out;const auto it=presets_.find(key);
  if(it==presets_.end())return out;
  const auto& p=it->second;
  for(const auto& e:patch.entries()){
    if(p.scope==PresetScope::Global){
      const auto* prof=scope_profile(patch,e.fixture);
      if(prof&&prof->name==p.global_profile)out.push_back(e.fixture);
    }else if(preset_source(p,e.fixture))out.push_back(e.fixture);
  }
  return out;
}
Programmer::Result Programmer::apply_preset_at(int type, int slot,
                                              const std::vector<int>& targets, const PatchTable* patch) {
  if (!preset_key_valid(type, slot))
    return {false, "Preset " + std::to_string(type) + "." + std::to_string(slot) +
                       " is out of range (type 0.." + std::to_string(kMaxType) +
                       ", slot 0.." + std::to_string(kSlotStride - 1) + ")"};
  return apply_preset(preset_key(type, slot), targets, patch);
}

Programmer::Result Programmer::apply_preset(int number, const std::vector<int>& targets, const PatchTable* patch) {
  last_parameter_edits_.clear();
  // Print the address the user typed, not the internal key: a typed preset reads "1.2", a flat one reads
  // "1" as before. Printing 101002 in the response line would be an implementation detail leaking into
  // the one place an operator reads.
  const auto label_of = [](int key) { return preset_address_text(key); };
  if (number < kTypedPresetBase && !flat_preset_number_valid(number))
    return {false, "Preset " + std::to_string(number) +
                       " is out of range (flat presets are 0.." +
                       std::to_string(kTypedPresetBase - 1) + ")"};
  const auto it = presets_.find(number);
  if (it == presets_.end())
    return {false, "Preset " + label_of(number) + " does not exist"};
  if (targets.empty())
    return {false, "Preset: nothing is selected to apply it to"};
  const Preset& p = it->second;
  if(p.scope!=PresetScope::Legacy){
    if(!patch)return {false,"Scoped preset requires current patch"};
    const auto eligible=preset_eligible(number,*patch);
    const int global_source=!p.values.empty()?p.values.begin()->first:
       !p.attributes.empty()?p.attributes.begin()->first.first:0;
    std::size_t applied=0;
    auto candidate=*this;
    for(int target:targets){
      if(std::find(eligible.begin(),eligible.end(),target)==eligible.end())continue;
      const int src=p.scope==PresetScope::Global?global_source:target;
      const auto* profile=scope_profile(*patch,target);
      if(!profile)return {false,"Scoped preset: profile unavailable"};
      if(const auto v=p.values.find(src);v!=p.values.end()){
        if(resolve_dimmer(*patch,target).kind==DimmerKind::Unavailable)return {false,"Scoped preset: no usable dimmer"};
        candidate.last_parameter_edits_.insert({ProgrammerParameterKind::Dimmer,target,{}});
        candidate.values_[target]=v->second;candidate.released_.erase(target);
        candidate.dimmer_preset_[target]=number;candidate.preset_links_.dimmers[target]={number,src,{}};++applied;
      }
      for(auto a=p.attributes.lower_bound({src,{}});a!=p.attributes.end()&&a->first.first==src;++a){
        auto attr=profile->canonical_attribute(a->first.second);
        if(attr!=a->first.second||attr.empty())return {false,"Scoped preset: attribute mapping changed"};
        const auto key=std::make_pair(target,attr);
        candidate.last_parameter_edits_.insert({ProgrammerParameterKind::Attribute,key.first,key.second});
        candidate.attributes_[key]=a->second;candidate.released_attributes_.erase(key);
        candidate.attribute_preset_[key]=number;candidate.preset_links_.attributes[key]={number,src,a->first.second};++applied;
      }
    }
    if(!applied)return {false,"No selected fixture can use this scoped preset"};
    candidate.selection_=targets;candidate.selection_kind_=ObjectKind::Fixture;*this=std::move(candidate);
    return {true,"Applied "+label_of(number)+" scoped preset ("+std::to_string(applied)+" values)"};
  }

  // The recording is a list of source fixtures; each one owns ALL of its recorded
  // levels (its dimmer and every attribute). Mapping one level per target was wrong:
  // a fixture's attributes are ordered alphabetically, so a single target consumed
  // `blue` and dropped `red`/`green`, and the recall lit nothing but blue. The
  // mapping is source fixture -> target fixture, then all of that fixture's levels
  // are replayed onto it.
  std::map<int, int> source_to_target;
  {
    std::size_t i = 0;
    for (const auto& [src, unused] : p.values) {
      static_cast<void>(unused);
      // Source zero is selection-relative, not a recorded fixture. Its
      // dimmer value is applied separately to every target below; consuming
      // a target here could silently drop all mapped color attributes.
      if (src == 0) continue;
      if (i >= targets.size())
        break;
      source_to_target[src] = targets[i];
      ++i;
    }
    // A fixture that contributed only attributes (a colour-only profile has no dim)
    // still needs a target, otherwise its colour has nowhere to go.
    for (const auto& [key, unused] : p.attributes) {
      static_cast<void>(unused);
      if (source_to_target.count(key.first) != 0)
        continue;
      if (i >= targets.size())
        break;
      source_to_target[key.first] = targets[i];
      ++i;
    }
  }

  std::map<std::pair<int, std::string>, std::string> canonical;
  if (patch) {
    auto valid_intensity = [&](int target) {
      const auto* profile = find_profile(patch->type_of(target));
      return !profile || !profile->imported ||
             resolve_dimmer(*patch, target).kind != DimmerKind::Unavailable;
    };
    if (p.values.count(0))
      for (const int target : targets)
        if (!valid_intensity(target))
          return {false, "Preset: imported fixture " + std::to_string(target) + " has no usable dimmer"};
    for (const auto& [src, percent] : p.values) {
      static_cast<void>(percent);
      const auto t = source_to_target.find(src);
      if (src != 0 && t != source_to_target.end() && !valid_intensity(t->second))
        return {false, "Preset: imported fixture " + std::to_string(t->second) + " has no usable dimmer"};
    }
    std::set<std::pair<int, std::string>> mapped;
    for (const auto& [key, percent] : p.attributes) {
      static_cast<void>(percent);
      const auto t = source_to_target.find(key.first);
      if (t == source_to_target.end()) continue;
      const auto* profile = find_profile(patch->type_of(t->second));
      if (!profile || !profile->imported) continue;
      const auto attr = profile->canonical_attribute(key.second);
      if (!imported_mapping_valid(*patch, t->second) || attr.empty() ||
          is_dimmer_attribute(attr) || !mapped.emplace(t->second, attr).second)
        return {false, "Preset: imported fixture " + std::to_string(t->second) +
                       " cannot uniquely map " + key.second};
      canonical.emplace(key, attr);
    }
  }
  std::size_t applied = 0;
  // A source key 0 is a selection-relative preset (a simple dimmer preset whose tail has no
  // target channel): its level applies to EVERY selected target rather than the first one.
  if (const auto it0 = p.values.find(0); it0 != p.values.end()) {
    for (const int target : targets) {
      last_parameter_edits_.insert({ProgrammerParameterKind::Dimmer,target,{}});
      values_[target] = it0->second;
      released_.erase(target);
      dimmer_preset_[target] = number;
      preset_links_.dimmers[target]={number,0,{}};
      ++applied;
    }
  }
  for (const auto& [src, percent] : p.values) {
    if (src == 0)
      continue;
    const auto t = source_to_target.find(src);
    if (t == source_to_target.end())
      continue;
    last_parameter_edits_.insert({ProgrammerParameterKind::Dimmer,t->second,{}});
    values_[t->second] = percent;
    released_.erase(t->second);
    dimmer_preset_[t->second] = number;
    preset_links_.dimmers[t->second]={number,src,{}};
    ++applied;
  }
  for (const auto& [key, percent] : p.attributes) {
    const auto t = source_to_target.find(key.first);
    if (t == source_to_target.end())
      continue;
    const auto it_name = canonical.find(key);
    const auto& name = it_name == canonical.end() ? key.second : it_name->second;
    last_parameter_edits_.insert({ProgrammerParameterKind::Attribute,t->second,name});
    attributes_[{t->second, name}] = percent;
    released_attributes_.erase({t->second,name});
    attribute_preset_[{t->second, name}] = number;
    preset_links_.attributes[{t->second,name}]={number,key.first,key.second};
    ++applied;
  }
  selection_ = targets;
  selection_kind_ = ObjectKind::Fixture;
  return {true, "Applied preset " + label_of(number) + " to " +
                    std::to_string(targets.size()) + " fixture(s), " +
                    std::to_string(applied) + " value(s)"};
}

std::vector<int> Programmer::group_fixtures(int number) const {
  return group_kind(number)==ObjectKind::Fixture?group_members(number):std::vector<int>{};
}
std::vector<int> Programmer::group_members(int number) const {
  const auto it=groups_.find(number);
  return it==groups_.end()?std::vector<int>{}:it->second;
}
ObjectKind Programmer::group_kind(int number) const {
  if(!groups_.count(number))return ObjectKind::None;
  return channel_groups_.count(number)?ObjectKind::Channel:ObjectKind::Fixture;
}
std::size_t Programmer::delete_group(int number) {
  const auto count=groups_.erase(number);
  if(count){channel_groups_.erase(number);group_labels_.erase(number);}
  return count;
}
void Programmer::set_groups(std::map<int, std::vector<int>> groups,std::set<int> channel_groups) {
  groups_=std::move(groups);
  channel_groups_.clear();
  for(int n:channel_groups){
    const auto it=groups_.find(n);
    if(it!=groups_.end() && !it->second.empty() &&
        std::all_of(it->second.begin(),it->second.end(),[](int id){return id>0&&id<=512;}))
      channel_groups_.insert(n);
    else if(it!=groups_.end())groups_.erase(it); // invalid typed group, never reinterpret
  }
}

std::size_t Programmer::copy_preset(int from, int to, bool move) {
  // Same contract as copy_group and Console::copy_cue: 0 missing source, 1 fresh write,
  // 2 source == destination, 3 replaced an existing destination. A caller must never have to infer
  // the outcome from how many presets exist afterwards.
  //
  // The label travels with the look, like a group's name (audit R3 P0-A: copying left the label on
  // the source and the destination printed its old/absent name). A moved source loses its label too.
  const auto it = presets_.find(from);
  // An empty preset is not a preset: storing nothing and then copying it would duplicate an object
  // that carries no values, and the destination would look populated while doing nothing.
  if (it == presets_.end() || (it->second.values.empty() && it->second.attributes.empty()))
    return 0;
  if (from == to)
    return 2;
  const bool replaced = presets_.count(to) != 0;
  presets_[to] = it->second;
  const auto lbl = preset_labels_.find(from);
  if (lbl != preset_labels_.end()) {
    preset_labels_[to] = lbl->second;
    if (move)
      preset_labels_.erase(lbl);
  } else if (move) {
    preset_labels_.erase(from);
  }
  if (move) { presets_.erase(it); preset_links_.rekey(from,to); }
  refresh_preset_links();
  return replaced ? 3 : 1;
}

std::size_t Programmer::delete_preset(int number) {
  // Returns the real count, not a bool: a caller that reports "deleted" for a number the store never
  // held is claiming an effect that did not happen. The label and the readout sources go with the
  // look: a stale `plabel 105001 RED` survived Delete and printed on a name nobody stored (audit R3
  // P0-A). Anything that still names the deleted preset as its source loses that source too.
  const std::size_t erased = presets_.erase(number);
  refresh_preset_links();
  preset_labels_.erase(number);
  for (auto it = dimmer_preset_.begin(); it != dimmer_preset_.end();) {
    if (it->second == number)
      it = dimmer_preset_.erase(it);
    else
      ++it;
  }
  for (auto it = attribute_preset_.begin(); it != attribute_preset_.end();) {
    if (it->second == number)
      it = attribute_preset_.erase(it);
    else
      ++it;
  }
  return erased;
}

std::size_t Programmer::copy_group(int from, int to, bool move) {
  // Same return codes as Console::copy_cue, so a caller never has to infer what happened from the
  // number of objects: 0 missing source, 1 fresh write, 2 source==destination, 3 replaced.
  const auto it = groups_.find(from);
  if (it == groups_.end() || it->second.empty())
    return 0;
  if (from == to)
    return 2;
  const bool replaced = groups_.count(to) != 0;
  groups_[to] = it->second;
  if(channel_groups_.count(from))channel_groups_.insert(to);
  else channel_groups_.erase(to);
  // The NAME travels with the fixtures. A copy that kept the source's name on the destination and
  // left the source named too would give one label to two groups.
  const auto lbl = group_labels_.find(from);
  if (lbl != group_labels_.end()) {
    group_labels_[to] = lbl->second;
    if (move)
      group_labels_.erase(lbl);
  } else group_labels_.erase(to);
  if (move) {groups_.erase(it);channel_groups_.erase(from);}
  return replaced ? 3 : 1;
}

void Programmer::label_group(int number, const std::string& label) {
  // An empty label means "no name", which is not the same as a name of "". Keeping an
  // empty string would leave group_label unable to tell the two apart.
  if (label.empty())
    group_labels_.erase(number);
  else
    group_labels_[number] = label;
}

std::string Programmer::group_label(int number) const {
  const auto it = group_labels_.find(number);
  return it == group_labels_.end() ? std::string() : it->second;
}

void Programmer::set_group_labels(std::map<int, std::string> labels) {
  group_labels_ = std::move(labels);
}

void Programmer::refresh_preset_links() {
  resolve_preset_links(preset_links_,values_,attributes_,presets_);
  dimmer_preset_.clear();
  attribute_preset_.clear();
  for (const auto& [key,ref]:preset_links_.dimmers) dimmer_preset_[key]=ref.preset;
  for (const auto& [key,ref]:preset_links_.attributes) attribute_preset_[key]=ref.preset;
}
std::size_t Programmer::update_preset_original(int key) {
  const auto found=presets_.find(key);
  if (found==presets_.end()) return 0;
  std::size_t count=0;
  for (auto& [fixture,level]:found->second.values) {
    const auto v=values_.find(fixture);
    if (v!=values_.end()) { level=v->second; ++count; }
  }
  for (auto& [attribute,level]:found->second.attributes) {
    const auto v=attributes_.find(attribute);
    if (v!=attributes_.end()) { level=v->second; ++count; }
  }
  refresh_preset_links();
  return count;
}

void Programmer::set_presets(std::map<int, Preset> presets) {
  presets_ = std::move(presets);
  refresh_preset_links();
}

void Programmer::label_preset(int key, const std::string& label) {
  // Same rule as a group name: an empty label means "no name", which is not the same as a name of "".
  // Keeping an empty string would make preset_label unable to tell the two apart.
  if (key < 0)
    return;
  if (label.empty())
    preset_labels_.erase(key);
  else
    preset_labels_[key] = label;
}

std::string Programmer::preset_label(int key) const {
  const auto it = preset_labels_.find(key);
  return it == preset_labels_.end() ? std::string() : it->second;
}

void Programmer::set_preset_labels(std::map<int, std::string> labels) {
  preset_labels_ = std::move(labels);
}

int Programmer::dimmer_preset_of(int fixture) const {
  const auto it = dimmer_preset_.find(fixture);
  return it == dimmer_preset_.end() ? 0 : it->second;
}

int Programmer::attribute_preset_of(int fixture, const std::string& attribute) const {
  const auto it = attribute_preset_.find({fixture, attribute});
  return it == attribute_preset_.end() ? 0 : it->second;
}

std::string Programmer::preset_readout_text(int key, PresetReadoutFormat format) const {
  if (key == 0)
    return std::string();
  int type = 0;
  int slot = 0;
  const bool typed = preset_address_of(key, type, slot);
  const std::string number = typed ? std::to_string(type) + "." + std::to_string(slot)
                                   : std::to_string(key);
  const std::string name = preset_label(key);
  switch (format) {
  case PresetReadoutFormat::Numbers:
    return number;
  case PresetReadoutFormat::Names:
    // A preset without a name has no name to print: fall back to its number rather than an empty
    // cell, which would look like "no preset".
    return name.empty() ? number : name;
  case PresetReadoutFormat::NumbersAndNames:
    return name.empty() ? number : number + " " + name;
  }
  return number;
}

namespace {
bool expand_groups(const Programmer& p,const Selector& target,ObjectKind& kind,
                   std::vector<int>& members,std::string& error) {
  kind=ObjectKind::None;
  std::set<int> seen;
  for(int n:target.ordered_numbers()){
    const auto group=p.group_members(n);
    if(group.empty()){error="Group "+std::to_string(n)+" does not exist";return false;}
    const auto group_kind=p.group_kind(n);
    if(kind!=ObjectKind::None&&kind!=group_kind){
      error="Group: mixed Fixture and Channel groups are not representable";return false;
    }
    kind=group_kind;
    for(int id:group)if(seen.insert(id).second)members.push_back(id);
  }
  if(members.empty()){error="Group: needs a number";return false;}
  return true;
}
}
Programmer::Result Programmer::select(const Command& cmd) {
  if(cmd.target.kind==ObjectKind::Group){
    ObjectKind kind;std::vector<int> members;std::string error;
    if(!expand_groups(*this,cmd.target,kind,members,error))return {false,error};
    selection_=std::move(members);selection_kind_=kind;
    return {true,"group -> "+join_numbers(selection_,8)};
  }
  if (cmd.target.kind != ObjectKind::Fixture && cmd.target.kind != ObjectKind::Channel) {
    return {false, std::string("cannot select a ") + object_kind_name(cmd.target.kind) +
                       " in the programmer"};
  }
  selection_ = cmd.target.ordered_numbers();
  selection_kind_ = cmd.target.kind;
  return {true, std::string(object_kind_name(cmd.target.kind)) + " " +
                    join_numbers(selection_, 8)};
}

Programmer::Result Programmer::set_at(const Command& cmd, const PatchTable* patch, const ProgrammerPlaybackBase* playback) {
  // Group At addresses the members in their original namespace.
  Command resolved = cmd;
  if(cmd.target.kind==ObjectKind::Group){
    ObjectKind kind;std::vector<int> members;std::string error;
    if(!expand_groups(*this,cmd.target,kind,members,error))return {false,error};
    resolved.target.kind=kind;resolved.target.ranges.clear();
    for(int id:members)resolved.target.ranges.push_back(NumberRange{id,id});
  }
  if (resolved.target.kind != ObjectKind::Fixture && resolved.target.kind != ObjectKind::Channel) {
    return {false, std::string("At is only implemented for Fixture/Channel, not ") +
                       object_kind_name(cmd.target.kind)};
  }
  // An empty selector means "what is currently selected", which is what the Full and Zero
  // keys act on: on a desk you select fixtures, press Full, and nothing is re-named.
  // Without this, `At Full` with no selector was "no objects to set" -- a key that could
  // not work however the operator used it.
  if (resolved.target.ranges.empty() && !selection_.empty()) {
    resolved.target.kind = selection_kind_;
    resolved.target.ranges.clear();
    for (const int f : selection_) {
      NumberRange r;
      r.from = f;
      r.to = f;
      resolved.target.ranges.push_back(r);
    }
  }
  const auto nums = resolved.target.ordered_numbers();
  if (nums.empty())
    return {false, "no objects to set"};

  // An attribute command is not a dimmer level: `Fixture 1 At Red Full` must set
  // red and leave the dimmer alone. Storing it in values_ would silently
  // overwrite the dimmer, which is exactly the failure this split prevents.
  //
  // "dimmer" IS the intensity, under the name the encoder actually sends. The encoder knob is
  // labelled "Dimmer" (workspace.cpp's attribute table), main.cpp builds `At +5 Dimmer` from it, and
  // the parser lowercases the word to "dimmer". This test only knew "dim", so the Dimmer knob wrote
  // an entry into attributes_ under the name "dimmer" that resolves to no DMX channel at all --
  // measured: `At +10 Dimmer` returned ok=1 twice and left channel 1 at 0, while `At +10 dim` gave 26.
  // A knob that reports success and moves nothing is the worst case in this project's list.
  const std::string attr_name = cmd.attribute;
  const bool is_intensity = attr_name.empty() || attr_name == "dim" || attr_name == "dimmer";
  // Imported types have an explicit, validated channel map. Validate the entire
  // selected batch before touching any value, so unsupported parameters do not
  // become dead programmer/cue entries. Legacy native/unpatched behaviour is unchanged.
  std::map<int, std::string> canonical;
  if (patch && resolved.target.kind == ObjectKind::Fixture) {
    for (const int fixture : nums) {
      const auto* profile = find_profile(patch->type_of(fixture));
      if (!profile || !profile->imported)
        continue;
      if (!imported_mapping_valid(*patch, fixture))
        return {false, "Fixture " + std::to_string(fixture) + ": invalid imported channel mapping"};
      if (is_intensity) {
        if (resolve_dimmer(*patch, fixture).kind == DimmerKind::Unavailable)
          return {false, "Fixture " + std::to_string(fixture) + ": imported type has no declared dimmer"};
      } else {
        const auto name = profile->canonical_attribute(attr_name);
        if (name.empty())
          return {false, "Fixture " + std::to_string(fixture) + ": imported type has no attribute " + attr_name};
        canonical.emplace(fixture, name);
      }
    }
  }
  if (!is_intensity) {
    if (resolved.target.kind != ObjectKind::Fixture)
      return {false, "attributes are only implemented for fixtures, not " +
                         std::string(object_kind_name(resolved.target.kind))};
    for (const int n : nums) {
      const auto it_name = canonical.find(n);
      const auto& name = it_name == canonical.end() ? cmd.attribute : it_name->second;
      double v = 0.0;
      switch (cmd.at.mode) {
      case AtMode::Full:
        v = 100.0;
        break;
      case AtMode::Zero:
        v = 0.0;
        break;
      case AtMode::Absolute:
        v = cmd.at.percent;
        break;
      case AtMode::RelativeAdd:
      case AtMode::RelativeSub: {
        const auto it = attributes_.find({n, name});
        double fallback = patch ? imported_default_percent(*patch, n, name).value_or(0.0) : 0.0;
        if(playback) {
          const auto prior=playback->attributes.find({n,name});
          if(prior!=playback->attributes.end()) fallback=prior->second;
        }
        const auto inactive=released_attributes_.find({n,name});
        const double base = it != attributes_.end() ? it->second
            : inactive != released_attributes_.end() ? inactive->second : fallback;
        v = cmd.at.mode == AtMode::RelativeAdd ? base + cmd.at.percent
                                               : base - cmd.at.percent;
        v = std::clamp(v, 0.0, 100.0);
        break;
      }
      }
      last_parameter_edits_.insert({ProgrammerParameterKind::Attribute,n,name});
      attributes_[{n, name}] = v;
      released_attributes_.erase({n,name});
      attribute_preset_.erase({n, name});
      preset_links_.attributes.erase({n,name});
    }
    selection_ = nums;
    selection_kind_ = resolved.target.kind;
    return {true, "set " + std::to_string(nums.size()) + " fixture(s) " + cmd.attribute};
  }

  // Fixtures and channels are distinct namespaces. Writing both into values_
  // meant `Fixture 10 At 50` then `Channel 10 At 90` left one entry at 90.
  auto& dst = edit_map(resolved.target.kind);
  auto& inactive = resolved.target.kind==ObjectKind::Channel ? released_channels_ : released_;
  const char* noun = resolved.target.kind == ObjectKind::Channel ? "channel" : "fixture";

  // Align: spread levels evenly from the low value to the high one across the
  // selection in operator-entered order. One fixture gets the low value: there is no spread to
  // make, and inventing the midpoint would be a different command.
  if (cmd.align) {
    const double lo = cmd.at.mode == AtMode::Full ? 100.0 : cmd.at.percent;
    const double hi = cmd.align_to;
    for (std::size_t k = 0; k < nums.size(); ++k) {
      const double t = nums.size() == 1
                           ? 0.0
                           : static_cast<double>(k) /
                                 static_cast<double>(nums.size() - 1);
      last_parameter_edits_.insert({resolved.target.kind==ObjectKind::Channel?ProgrammerParameterKind::RawChannel:ProgrammerParameterKind::Dimmer,nums[k],{}});
      dst[nums[k]] = std::clamp(lo + (hi - lo) * t, 0.0, 100.0);
      inactive.erase(nums[k]);
      if (resolved.target.kind==ObjectKind::Fixture) { dimmer_preset_.erase(nums[k]); preset_links_.dimmers.erase(nums[k]); }
    }
    selection_ = nums;
    selection_kind_ = resolved.target.kind;
    return {true, "Aligned " + std::to_string(nums.size()) + " " + noun +
                      (nums.size() == 1 ? "" : "s") + " " + percent_text(lo) +
                      " Thru " + percent_text(hi)};
  }

  for (const int n : nums) {
    double v = 0.0;
    switch (cmd.at.mode) {
    case AtMode::Full:
      v = 100.0;
      break;
    case AtMode::Zero:
      v = 0.0;
      break;
    case AtMode::Absolute:
      v = cmd.at.percent;
      break;
    case AtMode::RelativeAdd:
    case AtMode::RelativeSub: {
      // Relative values use staged levels first; only an explicitly declared
      // default is a fallback for an absent imported fixture intensity.
      const auto it = dst.find(n);
      double fallback = patch && resolved.target.kind == ObjectKind::Fixture
          ? imported_default_percent(*patch, n, "dim").value_or(0.0) : 0.0;
      if(playback) {
        const auto& base=resolved.target.kind==ObjectKind::Fixture ? playback->fixtures : playback->channels;
        const auto current=base.find(n);
        if(current!=base.end()) fallback=current->second;
      }
      const auto prior=inactive.find(n);
      const double base = it != dst.end() ? it->second : prior != inactive.end() ? prior->second : fallback;
      v = cmd.at.mode == AtMode::RelativeAdd ? base + cmd.at.percent
                                             : base - cmd.at.percent;
      v = std::clamp(v, 0.0, 100.0);
      break;
    }
    }
    last_parameter_edits_.insert({resolved.target.kind==ObjectKind::Channel?ProgrammerParameterKind::RawChannel:ProgrammerParameterKind::Dimmer,n,{}});
    dst[n] = v;
    inactive.erase(n);
    if (resolved.target.kind == ObjectKind::Fixture) {
      dimmer_preset_.erase(n);
      preset_links_.dimmers.erase(n);
    }
  }
  selection_ = nums;
  selection_kind_ = resolved.target.kind;
  return {true, "At " + percent_text(cmd.at.mode == AtMode::Full ? 100.0 : cmd.at.percent) +
                    " -> " + std::to_string(nums.size()) +
                    (nums.size() == 1 ? " " : " ") + noun + (nums.size() == 1 ? "" : "s")};
}

Programmer::Result Programmer::clear_all() {
  released_.clear();
  released_channels_.clear();
  released_attributes_.clear();
  values_.clear();
  channels_.clear();
  // Colour/position levels are part of the programmer too. Leaving them behind
  // meant `Clear` wiped the dimmer but kept the colour, so a cleared rig could
  // still show the last colour someone programmed.
  attributes_.clear();
  dimmer_preset_.clear();
  attribute_preset_.clear();
  preset_links_={};
  selection_.clear();
  return {true, "programmer cleared"};
}

Programmer::Result Programmer::off(const Command& cmd) {
  // `Off` with no target clears the whole programmer, as on the console.
  if (cmd.target.empty())
    return clear_all();
  if (cmd.target.kind == ObjectKind::Preview)
    // Preview is a view owned by the console; the programmer has nothing to release.
    return {true, ""};
  if (cmd.target.kind != ObjectKind::Fixture && cmd.target.kind != ObjectKind::Channel)
    return {false, "Off is only implemented for Fixture/Channel"};

  auto& src = edit_map(cmd.target.kind);
  std::size_t removed = 0;
  for (const int n : cmd.target.numbers()) {
    removed += src.erase(n);
    removed += (cmd.target.kind==ObjectKind::Channel ? released_channels_ : released_).erase(n);
    // Off must drop that fixture's attributes as well, otherwise the level is
    // gone but its colour stays lit.
    if (cmd.target.kind == ObjectKind::Fixture) {
      dimmer_preset_.erase(n);
      preset_links_.dimmers.erase(n);
      for (auto it=released_attributes_.begin();it!=released_attributes_.end();) {
        if (it->first.first==n) { it=released_attributes_.erase(it); ++removed; }
        else ++it;
      }
      for (auto it = attributes_.begin(); it != attributes_.end();) {
        if (it->first.first == n) {
          attribute_preset_.erase(it->first);
          preset_links_.attributes.erase(it->first);
          it = attributes_.erase(it);
          ++removed;
        } else {
          ++it;
        }
      }
    }
    auto it = std::find(selection_.begin(), selection_.end(), n);
    if (cmd.target.kind == selection_kind_ && it != selection_.end())
      selection_.erase(it);
  }
  // Removing something that was never staged is not an error on a console, but
  // reporting the real count avoids the impression that work was done.
  return {true, "Off: " + std::to_string(removed) + " removed"};
}

Programmer::Result Programmer::apply(const Command& original, const PatchTable* patch, const ProgrammerPlaybackBase* playback) {
  last_parameter_edits_.clear();
  Command cmd = original;
  // New logical Channels are aliases for one patched device, not a U1 byte.
  // Canonicalize to the stable internal fixture identity before *any* edit,
  // so relative levels, presets, Clear, groups, cues and Off share existing
  // authored fixture semantics. Old cgroup and raw cue records are untouched.
  if (original.error.empty() && patch && patch->has_authored_channel_ids() &&
      original.target.kind == ObjectKind::Channel && !original.target.ranges.empty() &&
      (original.kind == CommandKind::Select || original.kind == CommandKind::SetAt ||
       original.kind == CommandKind::Off)) {
    cmd.target.kind = ObjectKind::Fixture;
    cmd.target.ranges.clear();
    for (int id : original.target.ordered_numbers()) {
      const auto* entry = patch->find_authored_channel_id(id);
      if (!entry || resolve_dimmer(*patch, entry->fixture).kind == DimmerKind::Unavailable) {
        last_ok_ = false;
        last_message_ = "Channel " + std::to_string(id) +
            ": no unique authored logical dimmer; use a declared Channel ID";
        return {false, last_message_};
      }
      cmd.target.ranges.push_back({entry->fixture, entry->fixture});
    }
    if (cmd.target.ranges.empty()) {
      last_ok_ = false;
      last_message_ = "Channel: empty logical selection";
      return {false, last_message_};
    }
  }
  if (!cmd.error.empty() && cmd.kind != CommandKind::Incomplete) {
    last_message_ = cmd.error;
    last_ok_ = false;
    return {false, last_message_};
  }
  Result r;
  switch (cmd.kind) {
  case CommandKind::Empty:
    r = {true, ""};
    break;
  case CommandKind::Clear:
    if(cmd.clear_all){r=clear_all();break;}
    // A/B measured against real grandMA2 onPC (evidence/ab-function-test.md row 5): the FIRST Clear
    // only drops the SELECTION and leaves the programmed values staged. On the desk, after
    // `Fixture 1 At 37` then `Clear`, the fixture cell still reads 37.0 and keeps its 200 red pixels;
    // only a second and third Clear walk the values down to empty. This port cleared everything on
    // the first press, which silently discarded work the operator had just done -- a data-loss
    // difference, not a cosmetic one.
    //
    // So: while anything is selected, Clear deselects; only once the selection is empty does it clear
    // the programmer. That reproduces the desk's progression (selection -> values -> empty) instead
    // of collapsing it into one step.
    if (!selection_.empty()) {
      selection_.clear();
      r = {true, ""};
    } else if (!values_.empty() || !channels_.empty() || !attributes_.empty()) {
      // Deactivate all staged parameters, retaining the output layer.
      for (const auto& [k,v] : values_) released_[k]=v;
      for (const auto& [k,v] : channels_) released_channels_[k]=v;
      for (const auto& [k,v] : attributes_) released_attributes_[k]=v;
      values_.clear();
      channels_.clear();
      attributes_.clear();
      dimmer_preset_.clear();
      attribute_preset_.clear();
      preset_links_={};
      r = {true, ""};
    } else {
      r = clear_all();
    }
    break;
  case CommandKind::Stage6ObjectAction:
    r={true,""};break; // actual show-owned objects are dispatched by Console
  case CommandKind::MatricksAction:
    r={false,"MAtricks ordered selection needs the Console"};break;
  case CommandKind::Highlight:
  case CommandKind::Solo:
    // Highlight is a view of the rig, so it belongs to the console and not to the
    // programmer. Accepting it here as a no-op keeps the programmer from reporting a
    // failure for a command the console handles correctly.
    r = {true, ""};
    break;
  case CommandKind::Preview:
  case CommandKind::PreviewEdit:
    // Preview is a view of the cue data, not a programmer edit: the console owns the loaded cue
    // and its editor flag, so the programmer accepts the verb and changes nothing.
    r = {true, ""};
    break;
  case CommandKind::Fix:
    // `Fix Executor n` marks an executor as fixed for all pages. That is SESSION state (it is what
    // paints the title orange -- §F2), not a programmer value, so the programmer accepts it as a
    // pass-through and the application performs it. Refusing here would report a failure for a
    // command the window implements.
    //
    // NOTE: this case is also the FIX for a real -Wswitch warning that appeared when the Fix kind was
    // added: `enumeration value 'Fix' not handled in switch`. Warnings stay fatal here, and the
    // warning was right -- a new kind with no arm would have fallen through to nothing.
    r = {true, ""};
    break;
  case CommandKind::Off:
    r = off(cmd);
    break;
  case CommandKind::Edit:
    // §B2 `Edit Fixture N` opens the Edit Fixture POP-UP, which is a window: the programmer owns
    // selection and values, not dialogs. Accepting it silently keeps the window free to open it;
    // refusing here would show a failure for a command that worked.
    r = {true, ""};
    break;
  case CommandKind::Select:
    if (cmd.select_if_output) { r={true,""}; break; } // Console owns effective output.
    // `Preset 1` recalls a stored look. It is a selection-style command because it
    // acts on the current selection rather than naming fixtures itself.
    if (cmd.target.kind == ObjectKind::Preset) {
      if (!selection_.empty() && selection_kind_ != ObjectKind::Fixture) {
        r = {false, "Preset: select fixtures, not raw channels"};
        break;
      }
      // A typed address ("5.1") must be applied as typed. The flat `numbers()` view truncates it to 5,
      // which is why this branch reads preset_addresses first -- measured: `Preset 5.1` and `Preset 5.9`
      // both arrive as 5 through numbers().
      if (!cmd.target.preset_addresses.empty()) {
        const auto [type, slot] = cmd.target.preset_addresses.front();
        if (slot > 0) {
          r = apply_preset_at(type, slot, selection_, patch);
          break;
        }
        // "Preset 5" with no slot: type only. That is not an address this model can resolve, and
        // guessing slot 1 would apply a preset the user did not name.
        r = {false, "Preset " + std::to_string(type) +
                        " needs a slot: type the address as " + std::to_string(type) + ".1"};
        break;
      }
      const auto numbers = cmd.target.numbers();
      if (numbers.empty()) {
        r = {false, "Preset: needs a number"};
        break;
      }
      if (!flat_preset_number_valid(numbers.front())) {
        r = {false, "Preset " + std::to_string(numbers.front()) +
                        " is out of range (flat presets are 0.." +
                        std::to_string(kTypedPresetBase - 1) +
                        "; typed addresses use t.s)"};
        break;
      }
      r = apply_preset(numbers.front(), selection_, patch);
      break;
    }
    r = select(cmd);
    break;
  case CommandKind::SetAt:
    if(cmd.recall_preset.kind==ObjectKind::Preset){
      Programmer candidate=*this;
      if(!cmd.target.ranges.empty()){
        Command select_cmd=cmd;select_cmd.kind=CommandKind::Select;
        auto selected=candidate.select(select_cmd);
        if(!selected.ok){r=selected;break;}
      }
      if(candidate.selection_kind()!=ObjectKind::Fixture||cmd.recall_preset.preset_addresses.size()!=1){r={false,"At Preset: select fixtures and one typed preset"};break;}
      const auto [type,slot]=cmd.recall_preset.preset_addresses.front();
      r=candidate.apply_preset_at(type,slot,candidate.selection(),patch);
      if(r.ok)*this=std::move(candidate);
    }else r = set_at(cmd, patch, playback);
    break;
  case CommandKind::Timing:
    // Fade/Delay set the timing the next Store records. That is the console's
    // business, not the programmer's, so nothing changes here.
    r = {true, ""};
    break;
  case CommandKind::Help:
    // §C8: `Store /?` / `Assign /?` ask for the OPTIONS OF THAT VERB. When the parser recognised a
    // trailing "/?" it keeps the verb in cmd.label, so answer for that verb instead of dumping the
    // whole command list -- a help request that ignores which command was named is not help.
    //
    // A verb with no documented option list here says so plainly rather than borrowing another
    // verb's options, which would be inventing syntax.
    if (!cmd.label.empty()) {
      std::string verb = cmd.label;
      for (char& ch : verb)
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
      if (verb == "store")
        r = {true, "Store options: Store Cue n | Store Cue n Block | Store Group n | "
                       "Store Preset n | Store Preset t.s | Store Preset t.s / Merge"};
      else if (verb == "assign")
        r = {true, "Assign options: Assign Executor n Sequence m | Assign Fixture n | "
                       "Assign Group n"};
      else if (verb == "update")
        r = {true, "Update options: Update Cue n"};
      else if (verb == "delete")
        r = {true, "Delete options: Delete Cue n | Delete Group n | Delete Preset n"};
      else if (verb == "copy")
        r = {true, "Copy options: Copy Cue a At Cue b | Copy Group a At Group b"};
      else if (verb == "move")
        r = {true, "Move options: Move Cue a At Cue b"};
      else if (verb == "goto")
        r = {true, "Goto options: Goto Cue n | Goto Cue n Executor e"};
      else
        r = {false, cmd.label + " has no option list in this port"};
      break;
    }
    r = {true,
         "Fixture n [Thru m] [At v] | Channel n [Thru m] [At v] | Off [Fixture n] | Clear | "
         "Fade s | Delay s | Store Cue n | Update Cue n | Go [Cue n] | Goto Cue n | "
         "Delete Cue n | Copy Cue a At Cue b | Move Cue a At Cue b | "
         "Label Cue n \"name\" | Patch Fixture n At Universe u Address a [Footprint f] | "
         "Effect n Period s [Base b] [Width w] [Phase ph] Fixture f [Thru g] | "
         "Save <file> | Load <file> | Assign Executor n Sequence m | Speed x | Nodes [broadcast] [ms] | "
         "Macro n \"cmd\" | Macro n | Store Cue n Block | At a Thru b (align) | "
         "Highlight [On|Off] | Solo [On|Off] | List | Black | Help"};
    break;
  // `List` answers "what do I actually have" without leaving the command line. It prints
  // the programmer's own pools, because that is where an operator's named things live:
  // groups and presets. Cues are listed by the Console, which owns them.
  case CommandKind::List: {
    std::string out;
    if (!groups_.empty()) {
      out = "Groups: ";
      for (const auto& [number, fixtures] : groups_) {
        out += std::to_string(number);
        const auto lab = group_labels_.find(number);
        if (lab != group_labels_.end() && !lab->second.empty())
          out += "=" + lab->second;
        out += "(" + std::to_string(fixtures.size()) + ") ";
      }
    }
    if (!presets_.empty()) {
      if (!out.empty())
        out += "| ";
      out += "Presets: ";
      for (const auto& [number, preset] : presets_) {
        // A typed preset must print as the address the user typed, not as its internal key -- the key
        // is an implementation detail and printing 100005 would be unreadable.
        out += preset_address_text(number);
        out += "(" + std::to_string(preset.values.size()) + ") ";
      }
    }
    if (out.empty())
      out = "nothing stored yet (no groups, no presets)";
    r = {true, out};
    break;
  }
  case CommandKind::Black:
    // The grand master belongs to the console; claiming it here would report a blackout
    // that never reached the wire.
    r = {false, "Black needs the console: run it through Console"};
    break;
  case CommandKind::View:
    // The viewport belongs to the window. Saying ok here would report a page change that
    // nothing drew, so the refusal is what keeps the reply honest; main.cpp handles it.
    r = {false, "Setup needs the window: run it through the application"};
    break;
  case CommandKind::Window:
    // Which window shows what is screen state. Only the screen can change it, so claiming
    // success here would report a window that never changed.
    r = {false, "Window needs the screen: run it through the application"};
    break;
  case CommandKind::Page:
    // The executor page is screen/session state, like Window and View. Claiming ok here would
    // report a page change that the grid never showed.
    r = {false, "Page needs the screen: run it through the application"};
    break;
  case CommandKind::Store:
    // `Store Group n` saves the current fixture selection as a group. Groups belong
    // to the programmer because it owns the selection, and they must survive Clear
    // (that is the point of a group), which is why they are not cleared with it.
    if (cmd.container.kind == ObjectKind::Preset || cmd.container.kind == ObjectKind::Group) {
      if (!cmd.target.empty() || cmd.block || cmd.cue_only || cmd.tracking_shield ||
          cmd.store_method != Command::StoreMethod::Overwrite) {
        r = {false, "Store Group/Preset: only the named object's Overwrite form is implemented"};
        break;
      }
    }
    if (cmd.container.kind == ObjectKind::Preset) {
      if(cmd.preset_scope!=PresetScope::Legacy){
        if(!patch||cmd.container.preset_addresses.size()!=1){
          r={false,"Scoped Store needs one typed preset address and patch"};break;
        }
        const auto [type,slot]=cmd.container.preset_addresses.front();
        r=store_scoped_preset(type,slot,cmd.preset_scope,*patch);break;
      }
      if (patch) {
        const auto error = validate_imported_levels(*patch, values_, attributes_);
        if (!error.empty()) {
          r = {false, "Store Preset: " + error};
          break;
        }
      }
      // Validate the ENTIRE address list before storing its first entry. A failed operation must
      // not overwrite an existing 5.1 merely because a later typed/flat address was invalid.
      if (values_.empty() && attributes_.empty()) {
        r = {false, "Store Preset: programmer has no fixture/attribute values"};
        break;
      }
      std::string msg;
      bool valid = true;
      if (!cmd.container.preset_addresses.empty()) {
        if (cmd.container.preset_addresses.size() != cmd.container.ranges.size()) {
          r = {false, "Store Preset: mixed typed and flat addresses are not supported"};
          break;
        }
        for (const auto& [type, slot] : cmd.container.preset_addresses) {
          if (slot <= 0 || !preset_key_valid(type, slot)) {
            r = {false, "Store Preset " + std::to_string(type) + "." + std::to_string(slot) +
                            " is out of range (use a valid type and slot 1.." + std::to_string(kSlotStride - 1) + ")"};
            valid = false;
            break;
          }
        }
        if (!valid) break;
        for(const auto& [type,slot]:cmd.container.preset_addresses){
          const auto found=presets_.find(preset_key(type,slot));
          if(found!=presets_.end()&&found->second.scope!=PresetScope::Legacy){
            r={false,"Scoped preset cannot be replaced by legacy Store; use Update"};valid=false;break;
          }
        }
        if(!valid)break;
        for (const auto& [type, slot] : cmd.container.preset_addresses) {
          const auto count = store_preset_at(type, slot);
          msg += (msg.empty() ? "" : ", ") + std::string("Preset ") + std::to_string(type) + "." +
                 std::to_string(slot) + " (" + std::to_string(count) + " values)";
        }
      } else {
        const auto numbers = cmd.container.numbers();
        for (const int n : numbers) {
          if (!flat_preset_number_valid(n)) {
            r = {false, "Store Preset " + std::to_string(n) + " is out of range (flat presets are 0.." +
                            std::to_string(kTypedPresetBase - 1) + "; typed addresses use t.s)"};
            valid = false;
            break;
          }
        }
        if (!valid) break;
        for (const int n : numbers) {
          const auto count = store_preset(n);
          msg += (msg.empty() ? "" : ", ") + std::string("Preset ") + std::to_string(n) +
                 " (" + std::to_string(count) + " values)";
        }
      }
      r = msg.empty() ? Result{false, "Store Preset needs a number"} : Result{true, "Stored " + msg};
      break;
    }
    if (cmd.container.kind == ObjectKind::Group) {
      if (selection_.empty() || (selection_kind_!=ObjectKind::Fixture && selection_kind_!=ObjectKind::Channel) ||
          std::any_of(selection_.begin(),selection_.end(),[&](int id){return id<=0 || (selection_kind_==ObjectKind::Channel&&id>512);})) {
        r = {false, "Store Group: requires a nonempty valid Fixture or U1 Channel selection"};
        break;
      }
      const auto numbers = cmd.container.numbers();
      if (numbers.empty() || std::any_of(numbers.begin(), numbers.end(), [](const int n) { return n <= 0; })) {
        r = {false, "Store Group: group numbers start at 1"};
        break;
      }
      std::string msg;
      for (const int n : numbers) {
        static_cast<void>(store_group(n));
        if (!msg.empty()) msg += ", ";
        msg += "Group " + std::to_string(n) + " (" + std::to_string(selection_.size()) + (selection_kind_==ObjectKind::Channel?" channels)":" fixtures)");
      }
      r = {true, "Stored " + msg};
      break;
    }
    // Everything else is the cue store, owned by Console. Reaching here means the
    // command ran without a console attached, which is a real limitation, not a
    // silent success.
    r = {false, "Store needs the cue engine: run it through Console"};
    break;
  case CommandKind::Delete:
    r = {false, "Delete needs the console: run it through Console"};
    break;
  case CommandKind::Update:
    // Update merges into an existing cue, which only the console's cue store can
    // do. Saying "ok" here would claim a cue changed when nothing did.
    r = {false, "Update needs the console: run it through Console"};
    break;
  case CommandKind::Label:
    r = {false, "Label needs the console: run it through Console"};
    break;
  case CommandKind::PlaybackFunction:
  case CommandKind::Go:
  case CommandKind::Goto:
    r = {false, "Go needs the cue engine: run it through Console"};
    break;
  case CommandKind::Save:
  case CommandKind::Load:
    // File access belongs to the console, not the programmer: the programmer
    // holds staged values, it does not own the cue store or effects.
    r = {false, "Save/Load need the console: run it through Console"};
    break;
  case CommandKind::Copy:
  case CommandKind::Move:
    r = {false, "Copy/Move need the console: run it through Console"};
    break;
  case CommandKind::StagePosition:
  case CommandKind::Patch:
    r = {false, "Patch needs the console: run it through Console"};
    break;
  case CommandKind::Effect:
    // Effects belong to the console's effect engine, which the programmer does not
    // own. Reporting ok here would claim motion that is not running.
    r = {false, "Effect needs the console: run it through Console"};
    break;
  case CommandKind::Assign:
    // Executors live in the bank the console was given, not in the programmer.
    r = {false, "Assign needs the console: run it through Console"};
    break;
  case CommandKind::Invert:
    // Inversion is a patch property, and the patch belongs to the console.
    r = {false, "Invert needs the console: run it through Console"};
    break;
  case CommandKind::Trigger:
    // A cue's trigger lives on the stored cue, which the console owns.
    r = {false, "Trigger needs the console: run it through Console"};
    break;
  case CommandKind::Speed:
    // The speed master drives the console's effect clock, which the programmer does
    // not own; claiming ok here would report a rate change that never happened.
    r = {false, "Speed needs the console: run it through Console"};
    break;
  case CommandKind::Nodes:
    // Discovery binds a socket and waits, which only the console does.
    r = {false, "Nodes needs the console: run it through Console"};
    break;
  case CommandKind::Macro:
    // Macros re-enter the command layer and can contain anything, so they belong to
    // the console, which owns both the store and the programmer it drives.
    r = {false, "Macro needs the console: run it through Console"};
    break;
  case CommandKind::Timer:
  case CommandKind::Pause:
  case CommandKind::Top:
  case CommandKind::Restart:
    // Timers live in the Console beside the playback state; the programmer has no timer store.
    r = {false, "Timers need the console: run it through Console"};
    break;
  case CommandKind::Invalid:
    r = {false, cmd.error.empty() ? "invalid command" : cmd.error};
    break;
  case CommandKind::Incomplete:
    // Not an error. The verb was understood and is waiting for its argument, so the programmer
    // does nothing yet but must not report failure: `ok` stays true and the message explains what
    // is missing. Spec C8: an incomplete command is not an unknown command.
    r = {true, cmd.error};
    break;
  }
  last_message_ = r.message;
  last_ok_ = r.ok;
  return r;
}


std::set<ProgrammerParameterKey> Programmer::parameter_edits_since(const Programmer& old)const{
 auto edited=last_parameter_edits_;
 auto diffs=[&](const auto& a,const auto& b,auto convert){
   for(const auto&[k,v]:a){auto it=b.find(k);if(it==b.end()||it->second!=v)edited.insert(convert(k));}
   for(const auto&[k,v]:b){auto it=a.find(k);if(it==a.end()||it->second!=v)edited.insert(convert(k));}
 };
 auto dim=[](int n){return ProgrammerParameterKey{ProgrammerParameterKind::Dimmer,n,{}};};
 auto ch=[](int n){return ProgrammerParameterKey{ProgrammerParameterKind::RawChannel,n,{}};};
 auto attr=[](const auto& a){return ProgrammerParameterKey{ProgrammerParameterKind::Attribute,a.first,a.second};};
 diffs(values_,old.values_,dim);diffs(released_,old.released_,dim);diffs(preset_links_.dimmers,old.preset_links_.dimmers,dim);
 diffs(channels_,old.channels_,ch);diffs(released_channels_,old.released_channels_,ch);
 diffs(attributes_,old.attributes_,attr);diffs(released_attributes_,old.released_attributes_,attr);diffs(preset_links_.attributes,old.preset_links_.attributes,attr);
 return edited;
}
void Programmer::restore_parameter_keys(const Programmer& old,const std::set<ProgrammerParameterKey>& keys){
 auto restore=[](auto& to,const auto& from,const auto& k){auto it=from.find(k);if(it==from.end())to.erase(k);else to[k]=it->second;};
 for(const auto& k:keys){
   if(k.kind==ProgrammerParameterKind::Dimmer){restore(values_,old.values_,k.number);restore(released_,old.released_,k.number);restore(dimmer_preset_,old.dimmer_preset_,k.number);restore(preset_links_.dimmers,old.preset_links_.dimmers,k.number);}
   else if(k.kind==ProgrammerParameterKind::RawChannel){restore(channels_,old.channels_,k.number);restore(released_channels_,old.released_channels_,k.number);}
   else{auto a=std::pair{k.number,k.attribute};restore(attributes_,old.attributes_,a);restore(released_attributes_,old.released_attributes_,a);restore(attribute_preset_,old.attribute_preset_,a);restore(preset_links_.attributes,old.preset_links_.attributes,a);}
 }
}
void Programmer::retain_active_parameters(const std::set<ProgrammerParameterKey>& allowed){
 for(auto it=values_.begin();it!=values_.end();)if(!allowed.count({ProgrammerParameterKind::Dimmer,it->first,{}})){dimmer_preset_.erase(it->first);preset_links_.dimmers.erase(it->first);it=values_.erase(it);}else ++it;
 for(auto it=channels_.begin();it!=channels_.end();)if(!allowed.count({ProgrammerParameterKind::RawChannel,it->first,{}}))it=channels_.erase(it);else ++it;
 for(auto it=attributes_.begin();it!=attributes_.end();)if(!allowed.count({ProgrammerParameterKind::Attribute,it->first.first,it->first.second})){attribute_preset_.erase(it->first);preset_links_.attributes.erase(it->first);it=attributes_.erase(it);}else ++it;
}
} // namespace gma2port
