#pragma once

#include "gma2port/camera_pool.hpp"
#include "gma2port/form_pool.hpp"
#include <iosfwd>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace gma2port {

// Strict record sections, intended for the existing own-show/profile
// transaction. Native data is never rewritten. An absent section is
// separately observable (legacy own files). The caller must parse into a
// staging reader and call finish() before replacing live objects.
enum class PoolRecordStatus { NotMine, Accepted, Rejected };
struct CameraPoolRecords {
    bool seen=false,complete=true;
    int selected=0;
    std::map<int,CameraObject> objects;
    PoolRecordStatus read(std::string_view,std::string& error);
    [[nodiscard]] bool finish(std::string& error)const;
};
// Each actual user-profile slot owns an independent camera pool.
struct SavedCameraPool {
    std::map<int,CameraObject> objects;
    int selected=0;
    bool complete=true;
    bool operator==(const SavedCameraPool&)const=default;
};
struct SavedCameraProfiles {
    unsigned active=0;
    std::map<unsigned,SavedCameraPool> profiles;
    bool operator==(const SavedCameraProfiles&)const=default;
};
struct CameraProfilesRecords {
    bool seen=false;
    SavedCameraProfiles data;
    PoolRecordStatus read(std::string_view,std::string& error);
    [[nodiscard]] bool finish(std::string& error)const;
private:
    unsigned expected_=0,current_=0;
    CameraPoolRecords camera_;
    std::size_t total_=0;
};
bool write_camera_profiles_records(std::ostream&,const SavedCameraProfiles&,std::string& error);

struct SavedFormPool {
    std::map<int,FormObject> objects;
    int selected=0;
    bool complete=true;
    bool operator==(const SavedFormPool&)const=default;
};
struct FormPoolRecords {
    bool seen=false,complete=true;
    int selected=0;
    std::map<int,FormObject> objects;
    PoolRecordStatus read(std::string_view,std::string& error);
    [[nodiscard]] bool finish(std::string& error)const;
private:
    struct Counts {std::size_t segments=0,points=0,graphs=0;std::vector<std::size_t> native_points;};
    std::map<int,Counts> expected_;
    std::size_t total_segments_=0,total_points_=0,total_native_points_=0;
};

bool write_camera_pool_records(std::ostream&,const std::map<int,CameraObject>&,int selected,bool complete,std::string& error);
bool write_form_pool_records(std::ostream&,const std::map<int,FormObject>&,int selected,bool complete,std::string& error);
inline bool write_camera_pool_records(std::ostream& out,const CameraStore& p,std::string& error){
    return write_camera_pool_records(out,p.objects(),p.selected(),p.pool_complete(),error);
}
inline bool write_form_pool_records(std::ostream& out,const FormStore& p,std::string& error){
    return write_form_pool_records(out,p.objects(),p.selected(),p.pool_complete(),error);
}

// An Effect's actual sampled scalar segment set when it references a
// captured local Form graph. The source slot is provenance, not a claim of
// live bidirectional native form linking. Retain the exact curve even if
// the Form is later renamed/deleted. The central show reader must check
// that each record corresponds to an actual saved Effect and that custom
// effects have a valid explicit curve, rather than a default fallback.
struct StoredEffectCurve {
    int source_form=0;
    std::vector<gma2::EffectCurveSegment> curve;
    bool operator==(const StoredEffectCurve&)const;
};
struct EffectCurveRecords {
    std::map<int,StoredEffectCurve> objects;
    PoolRecordStatus read(std::string_view,std::string& error);
    [[nodiscard]] bool finish(std::string& error)const;
private:
    std::map<int,std::size_t> expected_;
    std::size_t total_=0;
};
bool write_effect_curve_records(std::ostream&,const std::map<int,StoredEffectCurve>&,std::string& error);

} // namespace gma2port
