#pragma once
#include "gma2port/executor.hpp"
#include "gma2port/programmer.hpp"
#include <map>
#include <optional>
#include <string>
#include <vector>
namespace gma2port {
// Actual local group intensity masters. This model does not assume that a
// native class98 target is an executable Group or special master. Physical
// identity and actual current Group membership must both resolve.
enum class GroupMasterMode { Positive, Negative, Additive };
struct GroupMasterAddress {unsigned page=1,executor=1;auto operator<=>(const GroupMasterAddress&)const=default;};
struct GroupMasterBinding {GroupMasterAddress address;int group=0;GroupMasterMode mode=GroupMasterMode::Positive;double level=1;bool operator==(const GroupMasterBinding&)const=default;};
struct GroupMasterResult {bool ok=false;std::string message;};
struct GroupMasterCard {GroupMasterBinding binding;std::string label;bool available=false;std::vector<int> members;std::string diagnostic;};
struct GroupMasterPicture {std::map<int,double> intensities;std::map<int,double> factors,additive;std::size_t unavailable=0;[[nodiscard]] bool ok()const{return unavailable==0;}};
class GroupMasterStore {
public:
    [[nodiscard]] const std::map<GroupMasterAddress,GroupMasterBinding>& bindings()const{return bindings_;}
    [[nodiscard]] const GroupMasterBinding* find(GroupMasterAddress)const;
    [[nodiscard]] GroupMasterResult restore(std::map<GroupMasterAddress,GroupMasterBinding>);
    [[nodiscard]] GroupMasterResult assign(const ExecutorBank&,const Programmer&,GroupMasterAddress,int group,GroupMasterMode);
    [[nodiscard]] GroupMasterResult erase(GroupMasterAddress);
    [[nodiscard]] GroupMasterResult set_level(const ExecutorBank&,const Programmer&,GroupMasterAddress,double);
    [[nodiscard]] GroupMasterResult set_mode(const ExecutorBank&,const Programmer&,GroupMasterAddress,GroupMasterMode);
    [[nodiscard]] GroupMasterResult set_all(const ExecutorBank&,const Programmer&,GroupMasterMode,double);
    [[nodiscard]] GroupMasterCard card(const ExecutorBank&,const Programmer&,GroupMasterAddress)const;
    // The local scalar rule implements independently documented same-mode
    // positive HTP, negative minimum, and additive HTP. Mixed mode precedence
    // is an explicit local policy: additive HTP then the lower limiting factor.
    // Feed the actual winning fixture intensities before grand master/solo.
    // Never scale an unrelated raw DMX byte as if it were a fixture dimmer.
    // If any binding is invalid, this is NOT an authorized output picture.
    // Caller must refuse the conflicting edit or preserve its last safe frame.
    [[nodiscard]] GroupMasterPicture apply(const ExecutorBank&,const Programmer&,const std::map<int,double>&)const;
private:
    std::map<GroupMasterAddress,GroupMasterBinding> bindings_;
};
[[nodiscard]] const char* group_master_mode_name(GroupMasterMode);
}
