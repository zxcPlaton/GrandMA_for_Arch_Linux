#include "gma2port/camera_form_io.hpp"
#include <cassert>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

using namespace gma2port;
namespace {
template<class Reader>
bool parse(const std::string& data,Reader& reader,std::string& error){
    std::istringstream in(data);std::string line;
    while(std::getline(in,line)){
        const auto status=reader.read(line,error);
        if(status!=PoolRecordStatus::Accepted)return false;
    }
    return reader.finish(error);
}
void replace_first(std::string& s,const std::string& from,const std::string& to){
    const auto at=s.find(from);assert(at!=std::string::npos);s.replace(at,from.size(),to);
}
}
int main(){
    std::string error;
    CameraStore camera;
    StageCamera a;a.target={.123456789f,2.25f,3.75f};a.yaw=-32.123456f;a.pitch=81.123456f;a.distance=12.345678f;a.roll=2.125f;a.fov_radians=1.23456789f;
    assert(camera.store(7,a).ok&&camera.label(7,"Local \"quoted\" \\ lens").ok&&camera.set_step_through(7,false).ok);
    // Exact selected native pose, unresolved orthographic slot, and pool
    // incomplete state must survive own profile conversion, without claiming
    // either controller or Step Through was decoded.
    CameraObject native;native.number=11;native.name="Native perspective";native.origin=CameraOrigin::NativePerspective;native.pose=a;native.pose->wireframe=true;
    native.native_type=8;native.step_through.reset();native.diagnostic="Native controller unknown";
    CameraObject orthographic;orthographic.number=14;orthographic.name="Native 2D";orthographic.origin=CameraOrigin::NativeUnavailable;
    orthographic.native_type=9;orthographic.step_through.reset();orthographic.diagnostic="Orthographic unavailable";
    auto cameras=camera.objects();cameras.emplace(11,native);cameras.emplace(14,orthographic);
    assert(camera.replace(cameras,14,false).ok);
    std::ostringstream cam;assert(write_camera_pool_records(cam,camera,error));
    CameraPoolRecords cr;assert(parse(cam.str(),cr,error)&&cr.seen&&cr.objects==camera.objects()&&cr.selected==14&&!cr.complete);
    CameraPoolRecords absent;assert(absent.finish(error)&&!absent.seen);
    CameraPoolRecords duplicate;assert(!parse(cam.str()+cam.str(),duplicate,error));
    CameraPoolRecords bad_selected;auto bad=cam.str();replace_first(bad,"camera-pool 14 0","camera-pool 9999 0");assert(!parse(bad,bad_selected,error));
    CameraPoolRecords bad_quote;bad=cam.str();replace_first(bad,"\"Native 2D\"","Native2D");assert(!parse(bad,bad_quote,error));
    CameraPoolRecords bad_pose;bad=cam.str();replace_first(bad,"camera-object 7 0 0 0 0 1","camera-object 7 0 0 0 0 0");assert(!parse(bad,bad_pose,error));
    CameraPoolRecords other;assert(other.read("cue 1 1",error)==PoolRecordStatus::NotMine);

    SavedCameraProfiles profiles{3,{{1,{camera_factory_library(),1,true}},{3,{camera.objects(),14,false}}}};
    std::ostringstream profile_text;assert(write_camera_profiles_records(profile_text,profiles,error));
    CameraProfilesRecords profile_reader;assert(parse(profile_text.str(),profile_reader,error)&&profile_reader.seen&&profile_reader.data==profiles);
    CameraProfilesRecords broken_profile;bad=profile_text.str();replace_first(bad,"camera-profile 3","camera-profile 1");assert(!parse(bad,broken_profile,error));
    CameraProfilesRecords absent_profile;assert(absent_profile.finish(error)&&!absent_profile.seen);
    CameraProfilesRecords wrong_active;bad=profile_text.str();replace_first(bad,"camera-profiles 3 2","camera-profiles 2 2");assert(!parse(bad,wrong_active,error));

    FormStore forms;auto stock=form_factory_library();assert(forms.replace(stock).ok);
    assert(forms.store_points(31,{{0,.125f},{.33333334f,.87654321f},{1,.0123456f}},FormPointMode::Linear).ok);
    assert(forms.label(31,"Local graph \"1\" \\").ok);
    assert(forms.store_points(47,{{0,1},{.25f,0},{.75f,.5f},{1,1}},FormPointMode::Step).ok);
    FormObject raw;raw.number=58;raw.name="Unknown native multi graph";raw.origin=FormOrigin::NativeUnavailable;raw.diagnostic="Opaque point mode";
    raw.native_graphs={{"X",{{.75f,1,1},{.25f,.33333334f,0},{0,.5f,4294967295u}}},{"Y",{{.125f,.9876543f,1}}}};
    auto all=forms.objects();all.emplace(raw.number,raw);
    FormObject matched;matched.number=60;matched.name="Saved native analytic";matched.origin=FormOrigin::NativeFactoryApproximation;
    matched.engine_alias="Cos";matched.curve=cosine_curve();matched.diagnostic="Scalar approximation";matched.native_graphs={{"",{{0,1,1},{.5f,0,1}}}};
    all.emplace(matched.number,matched);assert(forms.replace(all,58,false).ok);
    std::ostringstream f;assert(write_form_pool_records(f,forms,error));
    FormPoolRecords fr;assert(parse(f.str(),fr,error)&&fr.seen&&fr.objects==forms.objects()&&fr.selected==58&&!fr.complete);
    // Verified source order, not normalized/sorted, and opaque flags exact.
    assert(fr.objects.at(58).native_graphs[0].points[0].x==.75f&&fr.objects.at(58).native_graphs[0].points[2].opaque_flag==4294967295u);
    assert(fr.objects.at(31).points==forms.find(31)->points&&fr.objects.at(47).point_mode==FormPointMode::Step);
    FormPoolRecords duplicate_form;assert(!parse(f.str()+f.str(),duplicate_form,error));
    FormPoolRecords no_header;auto first_newline=f.str().find('\n');assert(!parse(f.str().substr(first_newline+1),no_header,error));
    FormPoolRecords bad_point;bad=f.str();replace_first(bad,"form-native-point 58 0 0","form-native-point 58 0 1");assert(!parse(bad,bad_point,error));
    FormPoolRecords incomplete;bad=f.str();bad.erase(bad.rfind("form-native-point 60 0 1"));assert(!parse(bad,incomplete,error));
    FormPoolRecords bad_origin;bad=f.str();replace_first(bad,"form-object 31 0","form-object 31 98");assert(!parse(bad,bad_origin,error));
    FormPoolRecords old;assert(old.finish(error)&&!old.seen);

    std::map<int,StoredEffectCurve> effects{{77,{31,forms.find(31)->curve}},{99,{47,forms.find(47)->curve}},{123,{0,sine_curve()}}};
    std::ostringstream e;assert(write_effect_curve_records(e,effects,error));
    EffectCurveRecords ec;assert(parse(e.str(),ec,error)&&ec.objects==effects);
    EffectEngine engine;Effect original;original.number=77;original.fixtures={1};original.base=50;original.width=100;original.period=2;original.curve=effects.at(77).curve;
    engine.put(original);auto loaded=original;loaded.curve=ec.objects.at(77).curve;
    assert(EffectEngine::sample(original,.2166667)==EffectEngine::sample(loaded,.2166667));
    EffectCurveRecords invalid;bad=e.str();replace_first(bad,"effect-segment 77 0","effect-segment 77 1");assert(!parse(bad,invalid,error));
    EffectCurveRecords missing;bad=e.str();bad.erase(bad.rfind("effect-segment"));assert(!parse(bad,missing,error));
    auto invalid_curve=effects;invalid_curve.at(77).curve[0].coefficients[1]=std::numeric_limits<float>::infinity();
    std::ostringstream rejected;assert(!write_effect_curve_records(rejected,invalid_curve,error));
    std::cout<<"Strict Camera/Form own records and exact custom Effect curves: round-trip, sparse/unknown/source order, malformed transaction refusal PASS\n";
}
