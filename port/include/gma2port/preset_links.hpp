#pragma once
#include <map>
#include <string>
#include <utility>
#include <algorithm>
#include <cmath>

namespace gma2port {

// Exact source parameter captured when a preset is applied. Source and target
// fixture numbers may differ; never recompute the mapping from a later selection.
struct PresetLink {
    int preset=0;
    int source_fixture=0;
    std::string source_attribute; // empty = dimmer
    bool operator==(const PresetLink&) const = default;
};
struct PresetLinks {
    std::map<int,PresetLink> dimmers;
    std::map<std::pair<int,std::string>,PresetLink> attributes;
    bool operator==(const PresetLinks&) const = default;
    [[nodiscard]] bool empty() const { return dimmers.empty() && attributes.empty(); }
    void rekey(int from,int to) {
        for (auto& [key,ref]:dimmers) if (ref.preset==from) ref.preset=to;
        for (auto& [key,ref]:attributes) if (ref.preset==from) ref.preset=to;
    }
};

// The numeric fallback is always retained. On deletion or an incompatible
// replacement, detach the link; a later preset reusing the number must not
// silently acquire historical cues. No synthetic source lookup by target ID.
template<class Presets,class Values,class Attributes>
void resolve_preset_links(PresetLinks& links,Values& values,Attributes& attrs,const Presets& presets) {
    for (auto it=links.dimmers.begin();it!=links.dimmers.end();) {
        const auto& ref=it->second;
        const auto p=presets.find(ref.preset);
        const auto target=values.find(it->first);
        if (p!=presets.end() && target!=values.end() && ref.source_attribute.empty()) {
            const auto v=p->second.values.find(ref.source_fixture);
            if (v!=p->second.values.end() && std::isfinite(v->second) && v->second>=0 && v->second<=100) {
                target->second=v->second; ++it; continue;
            }
        }
        it=links.dimmers.erase(it);
    }
    for (auto it=links.attributes.begin();it!=links.attributes.end();) {
        const auto& ref=it->second;
        const auto p=presets.find(ref.preset);
        const auto target=attrs.find(it->first);
        if (p!=presets.end() && target!=attrs.end() && !ref.source_attribute.empty()) {
            const auto v=p->second.attributes.find({ref.source_fixture,ref.source_attribute});
            if (v!=p->second.attributes.end() && std::isfinite(v->second) && v->second>=0 && v->second<=100) {
                target->second=v->second; ++it; continue;
            }
        }
        it=links.attributes.erase(it);
    }
}

template<class Values,class Attributes>
void replace_parameter_links(PresetLinks& destination,const PresetLinks& source,
                             const Values& values,const Attributes& attrs) {
    for (const auto& [key,level]:values) {
        const auto found=source.dimmers.find(key);
        if (found==source.dimmers.end()) destination.dimmers.erase(key);
        else destination.dimmers[key]=found->second;
    }
    for (const auto& [key,level]:attrs) {
        const auto found=source.attributes.find(key);
        if (found==source.attributes.end()) destination.attributes.erase(key);
        else destination.attributes[key]=found->second;
    }
}
}
