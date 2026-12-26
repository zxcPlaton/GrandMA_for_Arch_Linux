// Mini Executor zone separation, and the executor state colour code.
//
// The desk splits a Mini Executor into three independent interactive zones: the title opens the
// Assign Menu, the middle opens the temporary sequence editor, and the keys below run their own
// function. The port used to treat the entire cell as one Go, which made the other two zones
// unreachable and made selecting an executor start it.
#include "gma2port/workspace.hpp"
#include "gma2port/console_panel.hpp"
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdio>
#include <utility>

using namespace gma2port;

// Production factory chrome: all printed addresses (including 216..220) and
// their hit zones share the paint geometry. A missing control cannot receive
// a hidden hit on a different numbered screen.
static void factory_screen_zones() {
    using Z=Workspace::ExecutorZone;
    using C=Workspace::Screen2Control;
    for(const auto [w,h]:{std::pair{1280,800},std::pair{1920,1111},
              std::pair{1692,1001},std::pair{1350,791},std::pair{850,500}}){
        Theme t;t.set_reference_chrome(true);t.attribute_context=false;t.set_workspace_screen(1);
        for(std::size_t i=0;i<20;++i){
            const auto card=Workspace::executor_cell_rect(w,h,t,i);
            const auto key=Workspace::executor_key_rect(w,h,t,i,0);
            assert(!card.empty()&&!key.empty());
            const int x=card.x+card.w/2;
            for(const auto [pt,zone]:{std::pair{card.y+1,Z::Title},std::pair{card.y+card.h/2,Z::Middle},
                                        std::pair{key.y+key.h/2,Z::Key}}){
                const auto hit=Workspace::executor_hit(w,h,t,x,pt);
                assert(hit&&hit.number==201+static_cast<int>(i)&&!hit.fader&&hit.zone==zone);
            }
        }
        for(const int n:{2,3,4}){
            t.set_workspace_screen(n);
            const auto area=Workspace::window_area_rect(w,h,t);
            assert(!Workspace::executor_hit(w,h,t,area.x+area.w/2,area.y+area.h/2));
            assert(Workspace::encoder_rect(w,h,t,0).empty() && Workspace::tab_rect(w,h,t,0).empty());
            const Rect rail=Workspace::view_button_rect(w,h,t,1);assert(!rail.empty());
            assert(!Workspace::executor_hit(w,h,t,rail.x+rail.w/2,rail.y+rail.h/2));
            if(n==2){
                for(auto c:{C::SelectedMaster,C::XFade,C::Select,C::GoBack,C::Go,C::ProgramTime,C::ExecTime}){
                    const auto q=Workspace::screen2_rect(w,h,t,c);
                    assert(!q.empty()&&Workspace::screen2_hit(w,h,t,q.x+q.w/2,q.y+q.h/2).control==c);
                }
                const auto lab=Workspace::encoder_label_rect(w,h,t,2);
                assert(Workspace::screen2_hit(w,h,t,lab.x+2,lab.y+2).control==C::EncoderLabel);
                const auto prec=Workspace::encoder_precision_rect(w,h,t,2);
                assert(Workspace::screen2_hit(w,h,t,prec.x+2,prec.y+2).control==C::NoControl);
                assert(Workspace::numbered_executor_rect(w,h,t,0).empty());
                continue;
            }
            assert(Workspace::command_rect(w,h,t).empty());
            assert(Workspace::encoder_label_rect(w,h,t,0).empty());
            assert(Workspace::layer_rect(w,h,t,0).empty());
            assert(Workspace::screen2_hit(w,h,t,42,h-12).control==C::NoControl);
            for(std::size_t i=0;i<30;++i){
                const auto q=Workspace::numbered_executor_rect(w,h,t,i);assert(!q.empty());
                const int num=(n==4?1:16)+int(i%15)+(i>=15?100:0),x=q.x+q.w/2;
                for(const auto [y,z]:{std::pair{q.y+1,Z::Title},std::pair{q.y+q.h/2,Z::Middle},
                                      std::pair{q.y+q.h-1,i<15?Z::Fader:Z::Key}}){
                    const auto p=Workspace::executor_hit(w,h,t,x,y);
                    assert(p&&p.number==num&&p.fader==(i<15)&&p.zone==z);
                }
                if(i<15){
                    assert(Workspace::executor_hit(w,h,t,q.x,q.y+q.h-1).level==0.0);
                    assert(Workspace::executor_hit(w,h,t,q.x+q.w-1,q.y+q.h-1).level==1.0);
                }
            }
        }
        // Both external screens keep a full independent workspace and ten
        // full-height view positions. Opening a bank replaces its canvas,
        // never creating hidden encoder or command input targets.
        using P=Workspace::ExternalExecutorPart;
        for(int external:{5,6}) {
            t.set_workspace_screen(external);t.extern_playback_bank=0;
            const auto area=Workspace::window_area_rect(w,h,t);
            assert(area.h>=h-3);
            assert(Workspace::command_rect(w,h,t).empty());
            assert(Workspace::tab_rect(w,h,t,0).empty()&&Workspace::layer_rect(w,h,t,0).empty());
            assert(Workspace::encoder_label_rect(w,h,t,0).empty());
            assert(Workspace::encoder_rect(w,h,t,0).empty());
            assert(Workspace::numbered_executor_rect(w,h,t,0).empty());
            assert(ConsolePanel::key_rect(w,h,t,ConsolePanel::find("CMD")).empty());
            assert(ConsolePanel::key_rect(w,h,t,ConsolePanel::find("Shortcut")).empty());
            assert(Workspace::view_button_rect(w,h,t,10).y>h*89/100);
            for(int bank:{1,2}) {
                t.extern_playback_bank=bank;
                assert(t.external_playback()&&t.numbered_playback());
                for(std::size_t i=0;i<30;++i){
                    const auto q=Workspace::numbered_executor_rect(w,h,t,i);
                    const int number=(bank==1?1:16)+int(i%15)+(i>=15?100:0);
                    assert(!q.empty()&&Workspace::numbered_executor_number(t,i)==number);
                    const auto title=Workspace::executor_hit(w,h,t,q.x+q.w/2,q.y+1);
                    const auto middle=Workspace::executor_hit(w,h,t,q.x+q.w/2,q.y+q.h*3/4);
                    assert(title.number==number&&title.zone==Z::Title&&title.fader==(i<15));
                    assert(middle.number==number&&middle.zone==Z::Middle);
                    if(i<15){
                        for(auto part:{P::UpperKey1,P::UpperKey2,P::LowerKey}){
                            const auto key=Workspace::external_executor_rect(w,h,t,i,part);
                            const auto hit=Workspace::executor_hit(w,h,t,key.x+key.w/2,key.y+key.h/2);
                            assert(hit.number==number&&hit.zone==Z::UnsupportedKey);
                        }
                        const auto track=Workspace::external_executor_rect(w,h,t,i,P::Track);
                        const auto hi=Workspace::executor_hit(w,h,t,track.x+track.w/2,track.y);
                        const auto lo=Workspace::executor_hit(w,h,t,track.x+track.w/2,track.y+track.h-1);
                        assert(hi.zone==Z::Fader&&hi.number==number&&hi.level==1.0);
                        assert(lo.zone==Z::Fader&&lo.number==number&&lo.level==0.0);
                    } else {
                        const auto key=Workspace::external_executor_rect(w,h,t,i,P::ButtonKey);
                        const auto hit=Workspace::executor_hit(w,h,t,key.x+key.w/2,key.y+key.h/2);
                        assert(hit.number==number&&hit.zone==Z::Key&&!hit.fader);
                    }
                }
                const auto left=Workspace::numbered_executor_rect(w,h,t,4);
                const auto right=Workspace::numbered_executor_rect(w,h,t,5);
                const int gap=(left.x+left.w+right.x)/2;
                assert(!Workspace::executor_hit(w,h,t,gap,left.y+left.h/2));
                const auto view=Workspace::view_button_rect(w,h,t,1);
                assert(!Workspace::executor_hit(w,h,t,view.x+view.w/2,view.y+view.h/2));
            }
        }
        t.set_executor_bank(0);
        // Actual onPC routes the same full bank inside every native host;
        // Command has no View rail, but 2..6 preserve the ten View slots.
        for(int host=1;host<=6;++host){
            t.set_workspace_screen(host);t.set_executor_bank(0);
            const auto normal_view=Workspace::view_button_rect(w,h,t,1);
            for(int bank=1;bank<=2;++bank){
                t.set_executor_bank(bank);
                assert(t.external_playback()&&t.numbered_playback()&&!t.encoder_screen());
                assert(Workspace::command_rect(w,h,t).empty());
                assert(Workspace::encoder_rect(w,h,t,0).empty()&&Workspace::layer_rect(w,h,t,0).empty());
                assert(Workspace::screen2_hit(w,h,t,42,h-12).control==C::NoControl);
                const auto area=Workspace::window_area_rect(w,h,t);
                assert(area.h>=h-3);
                const auto view=Workspace::view_button_rect(w,h,t,1);
                if(host==1){
                    assert(view.empty());
                    assert(ConsolePanel::key_rect(w,h,t,ConsolePanel::find("CMD")).empty());
                    assert(ConsolePanel::key_rect(w,h,t,ConsolePanel::find("Shortcut")).empty());
                    assert(ConsolePanel::key_rect(w,h,t,ConsolePanel::find("Please")).empty());
                }else {
                    assert(!view.empty()&&view.x==normal_view.x&&view.y==normal_view.y&&view.w==normal_view.w&&view.h==normal_view.h);
                    assert(!Workspace::executor_hit(w,h,t,view.x+view.w/2,view.y+view.h/2));
                }
                const auto nav=ConsolePanel::key_rect(w,h,t,ConsolePanel::find(bank==1?"Executor 1-15":"Executor 16-30"));
                assert(!nav.empty()&&ConsolePanel::key_at(w,h,t,nav.x+nav.w/2,nav.y+nav.h/2)==ConsolePanel::find(bank==1?"Executor 1-15":"Executor 16-30"));
                for(std::size_t i=0;i<30;++i){
                    const auto q=Workspace::numbered_executor_rect(w,h,t,i);
                    const int expected=(bank==1?1:16)+int(i%15)+(i>=15?100:0);
                    assert(!q.empty()&&Workspace::numbered_executor_number(t,i)==expected);
                    const auto hit=Workspace::executor_hit(w,h,t,q.x+q.w/2,q.y+1);
                    assert(hit.number==expected&&hit.zone==Z::Title&&hit.fader==(i<15));
                }
                t.set_executor_bank(0);
            }
        }
    }
}

int main() {
    factory_screen_zones();
    const std::pair<int, int> sizes[] = {{1600, 950}, {1280, 800}, {1920, 1080}};
    for (const auto& [w, h] : sizes) {
        Theme t;
        std::printf("=== %dx%d ===\n", w, h);

        // Each of the three zones must be reachable, and each must report ITS OWN zone.
        for (std::size_t i = 0; i < Workspace::kExecutorCells; ++i) {
            const Rect cell = Workspace::executor_cell_rect(w, h, t, i);
            assert(!cell.empty());

            const int title_h = std::max(10, cell.h / 5);
            // Title: a point inside the top band.
            const auto title = Workspace::executor_hit(w, h, t, cell.x + cell.w / 2,
                                                       cell.y + title_h / 2);
            assert(title && title.index == static_cast<int>(i));
            assert(title.zone == Workspace::ExecutorZone::Title);

            // Middle: a point below the title, above the bottom bar.
            const int mid_y = cell.y + title_h + (cell.h - title_h) / 2;
            const auto middle = Workspace::executor_hit(w, h, t, cell.x + cell.w / 2, mid_y);
            assert(middle && middle.index == static_cast<int>(i));
            assert(middle.zone == Workspace::ExecutorZone::Middle);

            // Key: the reference draws ONE wide assignment button per executor (FIX-24), so a
            // single reachable key zone is correct here and it must map to key index 0.
            for (std::size_t k = 0; k < 1; ++k) {
                const Rect kr = Workspace::executor_key_rect(w, h, t, i, k);
                assert(!kr.empty());
                // The key sits UNDER its own card and never strays sideways into a neighbour.
                assert(kr.x >= cell.x - 1);
                assert(kr.x + kr.w <= cell.x + cell.w + 1);
                const auto hit =
                    Workspace::executor_hit(w, h, t, kr.x + kr.w / 2, kr.y + kr.h / 2);
                assert(hit && hit.index == static_cast<int>(i));
                assert(hit.zone == Workspace::ExecutorZone::Key);
                assert(hit.key == k);
            }
            // A SECOND key must not exist: forty half-width keys under twenty cards was exactly the
            // defect the audit named, so its absence is asserted rather than assumed.
            assert(Workspace::executor_key_rect(w, h, t, i, 1).empty());
        }

        // The zones must be DISJOINT: a title click must never also be a middle click, or the
        // assign menu would open and the editor would open with it.
        const Rect cell0 = Workspace::executor_cell_rect(w, h, t, 0);
        int titles = 0, middles = 0;
        for (int y = cell0.y; y < cell0.y + cell0.h; ++y) {
            const auto hit = Workspace::executor_hit(w, h, t, cell0.x + cell0.w / 2, y);
            if (!hit)
                continue;
            if (hit.zone == Workspace::ExecutorZone::Title)
                ++titles;
            else if (hit.zone == Workspace::ExecutorZone::Middle)
                ++middles;
        }
        assert(titles > 0 && middles > 0);
        std::printf("  cell 0: %d title rows, %d middle rows\n", titles, middles);

        // A click far from any executor is not an executor hit.
        const auto nowhere = Workspace::executor_hit(w, h, t, 1, ConsolePanel::console_rect(w, h, t).y);
        assert(!nowhere);
    }

    // The state enum must cover the five documented title colours, and a view must default to
    // Normal rather than to a coloured state.
    Workspace::ExecutorView v;
    assert(v.state == Workspace::ExecutorState::Normal);
    std::printf("ok: executor zones are separate and the state defaults to Normal\n");

    // §F2: the five documented title colours, asserted rather than only drawn.
    {
        using gma2port::Workspace;
        std::uint32_t bg = 0, fg = 0;
        std::array<std::uint32_t, 5> bgs{};
        const std::array<Workspace::ExecutorState, 5> states = {
            Workspace::ExecutorState::Normal, Workspace::ExecutorState::Selected,
            Workspace::ExecutorState::Pinned, Workspace::ExecutorState::AssignOpen,
            Workspace::ExecutorState::EditorOpen};
        for (std::size_t i = 0; i < states.size(); ++i) {
            Workspace::executor_title_colours(states[i], bg, fg);
            bgs[i] = bg;
            // A readable title: the text must not be the band's own colour.
            assert(bg != fg);
        }
        // All five backgrounds distinct: two states that look the same are one state.
        for (std::size_t i = 0; i < bgs.size(); ++i)
            for (std::size_t j = i + 1; j < bgs.size(); ++j)
                assert(bgs[i] != bgs[j]);

        // SELECTED must be GREEN, because the spec names that colour. Green dominates the channels.
        const std::uint32_t sel = bgs[1];
        const unsigned r = (sel >> 16) & 0xFF, g = (sel >> 8) & 0xFF, b = sel & 0xFF;
        assert(g > r && g > b);

        // Normal is near-black.
        assert(((bgs[0] >> 16) & 0xFF) < 0x40);

        // EditorOpen is DARKER than AssignOpen so the two red states are distinguishable.
        const std::uint32_t asg = bgs[3], edt = bgs[4];
        const unsigned sum_asg = ((asg >> 16) & 0xFF) + ((asg >> 8) & 0xFF) + (asg & 0xFF);
        const unsigned sum_edt = ((edt >> 16) & 0xFF) + ((edt >> 8) & 0xFF) + (edt & 0xFF);
        assert(sum_edt < sum_asg);
        std::printf("ok: five title colours distinct, Selected green, EditorOpen darker than Assign\n");
    }

    std::printf("all executor zone tests passed\n");
    return 0;
}
