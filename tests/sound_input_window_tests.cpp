#include "gma2port/sound_input_window.hpp"
#include <cassert>
#include <cmath>
#include <iostream>
using namespace gma2port;
int main(){SoundInputModel m;assert(m.source_state()==SoundSourceState::Unavailable&&!m.effective_bpm()&&!m.submit_pcm(std::vector<float>{0}).ok);assert(m.configure("Synthetic test PCM",8000,1).ok);std::vector<float> quiet(800,0);assert(m.submit_pcm(quiet).ok&&!m.effective_bpm());assert(m.set_gain(.5).ok);std::vector<float> block(4000,0);for(int i=0;i<160;++i)block[static_cast<std::size_t>(i)]=1;for(int n=0;n<6;++n)assert(m.submit_pcm(block).ok);assert(m.detected_bpm()&&std::abs(*m.detected_bpm()-120)<1);assert(m.adjust_tempo(1).ok&&*m.effective_bpm()>230);for(int n=0;n<5;++n)assert(m.tap(n*.5).ok);assert(m.manual_bpm()&&std::abs(*m.effective_bpm()-120)<1);m.stop();assert(m.source_state()==SoundSourceState::Stopped&&!m.detected_bpm()&&m.manual_bpm());Surface canvas(300,200);Theme theme;render_sound_input_window(canvas,theme,{0,0,300,200},m);auto l=sound_input_layout({0,0,300,200});assert(sound_input_click(m,l.pane,l.source.x+1,l.source.y+1,1,6).consumed);std::cout<<"Actual PCM envelope/tempo, independent tap and no implicit source/output PASS\n";}
