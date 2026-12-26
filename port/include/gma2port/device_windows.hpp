#pragma once

#include "gma2port/pool.hpp"
#include "gma2port/surface.hpp"
#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace gma2port {

// A real device backend must explicitly supply observations. Neither a DMX
// patch nor outgoing Art-Net/sACN, or generic ArtPoll node discovery, implies
// an RDM response, a dimMA rack, or permission to manage either.
enum class DeviceAvailability { Unavailable, Disconnected, Live, ImportedSnapshot };
struct DeviceSource {
    DeviceAvailability availability=DeviceAvailability::Unavailable;
    std::string provider,diagnostic;
    std::optional<std::int64_t> observed_unix_seconds;
    bool complete=false; // complete inventory according to this source only
    [[nodiscard]] bool has_observation()const;
    [[nodiscard]] bool valid()const;
};
enum class DeviceStatus { Unknown, Normal, Warning, Alert, Offline };
using ObservedValue=std::variant<std::int64_t,std::uint64_t,double,std::string,std::vector<std::uint8_t>>;
struct DeviceField {
    std::string name,unit;
    ObservedValue value;
    [[nodiscard]] bool valid()const;
};
std::string device_field_text(const DeviceField&);

// ANSI E1.20 responder identity: actual manufacturer ID + 32-bit device ID.
// A selection/patch match is only a provider observation, never synthesized
// from equal fixture/DMX numbering.
struct RdmUid {
    std::uint16_t manufacturer=0;
    std::uint32_t device=0;
    auto operator<=>(const RdmUid&)const=default;
    [[nodiscard]] bool valid()const;
};
std::string rdm_uid_text(RdmUid);
enum class RdmMatch { Unknown, Matched, Unmatched };
struct RdmParameter {
    std::uint16_t pid=0,subdevice=0;
    DeviceField field;
    std::optional<bool> set_supported; // factual only; all UI actions read-only
};
struct RdmSensor {
    std::uint8_t number=0;
    std::string name,unit;
    std::optional<double> present,lowest,highest,recorded;
    DeviceStatus status=DeviceStatus::Unknown;
};
struct RdmDeviceRecord {
    RdmUid uid;
    std::optional<unsigned> universe,address,footprint;
    std::string label,manufacturer,model,fixture_type,fixture_name;
    RdmMatch match=RdmMatch::Unknown;
    std::optional<int> fixture,channel;
    DeviceStatus status=DeviceStatus::Unknown;
    std::vector<RdmParameter> parameters;
    std::vector<RdmSensor> sensors;
    [[nodiscard]] bool valid()const;
};
struct RdmSnapshot {DeviceSource source;std::vector<RdmDeviceRecord> records;};

// dimMA location is not a network DMX address. Records describe actual
// observed hierarchy, including each ancestor; missing children stay missing.
struct NdpPath {
    unsigned rack=0,crate=0,module=0,dimmer=0;
    auto operator<=>(const NdpPath&)const=default;
    [[nodiscard]] unsigned depth()const;
    [[nodiscard]] bool valid()const;
    [[nodiscard]] NdpPath parent()const;
};
std::string ndp_path_text(NdpPath);
struct NdpRecord {
    NdpPath path;
    std::string name;
    DeviceStatus status=DeviceStatus::Unknown;
    std::vector<DeviceField> properties,consumption,channel_configuration;
    std::vector<std::string> errors;
    [[nodiscard]] bool valid()const;
};
struct NdpLogRecord {
    NdpPath path;
    std::int64_t unix_seconds=0;
    DeviceStatus status=DeviceStatus::Unknown;
    std::string message;
};
struct NdpSnapshot {DeviceSource source;std::vector<NdpRecord> records;std::vector<NdpLogRecord> log;};
struct DeviceSnapshotResult {bool ok=false;std::string message;};
// Transactional bounded cache, supplied by an explicitly authorized real
// transport or verified import. No socket, polling, writes, enable switch or
// data inference. Rendering and clicks never invoke a provider.
class DeviceSnapshotStore {
public:
    [[nodiscard]] const RdmSnapshot& rdm()const{return rdm_;}
    [[nodiscard]] const NdpSnapshot& ndp()const{return ndp_;}
    [[nodiscard]] std::uint64_t revision()const{return revision_;}
    [[nodiscard]] DeviceSnapshotResult replace_rdm(RdmSnapshot);
    [[nodiscard]] DeviceSnapshotResult replace_ndp(NdpSnapshot);
private:
    RdmSnapshot rdm_;
    NdpSnapshot ndp_;
    std::uint64_t revision_=0;
};
class DeviceSnapshotProvider {
public:
    virtual ~DeviceSnapshotProvider()=default;
    // Future approved integration updates the cache outside paint/input.
    [[nodiscard]] virtual RdmSnapshot rdm_observation()const=0;
    [[nodiscard]] virtual NdpSnapshot ndp_observation()const=0;
};

// RDM Sheet (MA3.9): two independent filters and column sort. Unknown facts
// never count as a definite match/unmatch; report the number omitted.
enum class RdmFilter { All, CurrentFixtureType, Selection, AlertsWarnings, Unmatched };
enum class RdmSection { ParametersSensors, Parameters, Sensors };
enum class RdmColumn { Fixture, Channel, Name, Universe, Address, Uid, Model, Manufacturer, Label, Status };
struct RdmDynamicColumn {
    enum class Kind { Parameter, Sensor } kind=Kind::Parameter;
    std::uint16_t primary=0,subdevice=0; // PID or exact sensor number
    auto operator<=>(const RdmDynamicColumn&)const=default;
};
struct RdmWindowSettings {
    RdmFilter filter=RdmFilter::All;
    RdmSection section=RdmSection::ParametersSensors;
    RdmColumn sort=RdmColumn::Universe;
    bool ascending=true;
    std::optional<RdmDynamicColumn> dynamic_sort;
    [[nodiscard]] bool valid()const;
};
struct RdmSelectionContext {
    std::vector<int> selected_fixtures;
    std::optional<std::string> current_fixture_type;
    std::vector<int> selected_channels; // actual logical channel IDs, never DMX address guesses
};
struct RdmWindowState {
    RdmWindowSettings settings;
    std::size_t first_row=0,first_column=0,first_detail=0;
    std::optional<RdmUid> selected;
    int menu=-1; // 0 filter, 1 parameter/sensor display
    void cancel_transient(){selected.reset();menu=-1;first_row=first_column=first_detail=0;}
};
struct RdmWindowModel {
    std::vector<std::size_t> rows;
    std::vector<std::pair<RdmDynamicColumn,std::string>> dynamic_columns;
    std::size_t unknown_matches=0;
    std::string notice;
};
[[nodiscard]] RdmWindowModel rdm_window_model(const RdmSnapshot&,const RdmWindowSettings&,const RdmSelectionContext&);
struct DeviceWindowLayout {
    Rect frame,title,body,header,rows,details,notice,up,down,left,right,detail_up,detail_down,menu;
    std::array<Rect,4> title_buttons{};
    int font=12,row_height=20;
    std::size_t row_capacity=0,column_capacity=0,detail_capacity=0;
    std::vector<Rect> headers,menu_rows,cards;
    [[nodiscard]] Rect row_at(std::size_t)const;
    [[nodiscard]] Rect detail_at(std::size_t)const;
};
[[nodiscard]] DeviceWindowLayout rdm_window_layout(Rect frame,const RdmWindowState&,std::size_t column_count=10);
struct DeviceWindowAction {bool consumed=false,ok=true;std::string message;};
void render_rdm_window(Surface&,const Theme&,Rect,const DeviceSnapshotStore&,const RdmWindowState&,const RdmSelectionContext&);
DeviceWindowAction rdm_window_click(const DeviceSnapshotStore&,RdmWindowState&,const RdmSelectionContext&,Rect,int x,int y,int button,PendingVerb={});

// MA Dimmer Network: existing Normal/Dimmer/Log views and Status/Error/
// Property/Consumption readouts are display modes over real observations.
// Confirm Errors, identify, patch and remote configuration are not performed.
enum class NdpView { Normal, Dimmer, Log };
enum class NdpReadout { Status, Error, Property, Consumption };
struct NdpWindowSettings {
    NdpView view=NdpView::Normal;
    NdpReadout readout=NdpReadout::Status;
    [[nodiscard]] bool valid()const;
};
struct NdpWindowState {
    NdpWindowSettings settings;
    NdpPath location;
    std::size_t first_row=0,first_detail=0;
    void cancel_transient(){location={};first_row=first_detail=0;}
};
struct NdpWindowModel {
    NdpPath location;
    std::vector<std::size_t> children,details,logs;
    std::string notice;
};
[[nodiscard]] NdpWindowModel ndp_window_model(const NdpSnapshot&,const NdpWindowState&);
[[nodiscard]] DeviceWindowLayout ndp_window_layout(Rect,const NdpWindowState&);
void render_ndp_window(Surface&,const Theme&,Rect,const DeviceSnapshotStore&,const NdpWindowState&);
DeviceWindowAction ndp_window_click(const DeviceSnapshotStore&,NdpWindowState&,Rect,int x,int y,int button,PendingVerb={});

} // namespace gma2port
