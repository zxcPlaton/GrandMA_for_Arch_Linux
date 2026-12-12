#include "gma2/effect_curve.hpp"
#include <bit>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <vector>
namespace {
void require(bool value,const char* message){if(!value)throw std::runtime_error(message);}
void near(float actual,float expected){require(std::fabs(actual-expected)<0.000002F,"Effect curve numeric mismatch");}
template<class Exception=std::invalid_argument,class F> void rejects(F action){
 bool rejected=false;try{action();}catch(const Exception&){rejected=true;}
 require(rejected,"Invalid effect curve accepted");
}
using Segment=gma2::EffectCurveSegment;
// Deliberately linear selection and long-double arithmetic: independent of the
// production binary search/binary32 Horner evaluation; tolerance covers rounding.
float reference(std::span<const Segment> segments,float phase,std::optional<float> period){
 if(segments.empty())return 0.0F;
 const Segment* chosen=nullptr;
 for(const auto& segment:segments)if(segment.start<=phase)chosen=&segment;
 if(chosen==nullptr){chosen=period?&segments.back():&segments.front();if(period)phase=phase+*period;}
 long double value=chosen->coefficients[0];
 if(chosen->start<=phase){
  const long double x=static_cast<long double>(phase)-chosen->start;
  const auto& c=chosen->coefficients;
  value=c[0]+c[1]*x+c[2]*x*x+c[3]*x*x*x;
 }
 if(value<0.0L)return 0.0F;
 if(value>1.0L)return 1.0F;
 return static_cast<float>(value);
}
void test_pairs(){
 const auto hold=gma2::make_effect_curve_pair(0.0F,1.0F,0.25F,0.75F);
 require(hold.coefficients==std::array<float,4>{0.25F,0,0,0},"Two absent derivatives must retain original hold behavior");
 const std::vector<Segment> hold_segments{hold};
 for(float value:gma2::build_effect_curve_table(hold_segments))near(value,0.25F);
 const auto smooth=gma2::make_effect_curve_pair(0,1,0,1,0,0);
 require(smooth.coefficients==std::array<float,4>{0,0,3,-2},"Two zero derivatives must produce smoothstep");
 const auto ease_in=gma2::make_effect_curve_pair(0,1,0,1,0,std::nullopt);
 require(ease_in.coefficients==std::array<float,4>{0,0,1,0},"Start-only derivative mismatch");
 const auto ease_out=gma2::make_effect_curve_pair(0,1,0,1,std::nullopt,0);
 require(ease_out.coefficients==std::array<float,4>{0,2,-1,0},"End-only derivative mismatch");
 const auto descending=gma2::make_effect_curve_pair(0,1,1,0,-1,-1);
 require(descending.coefficients==std::array<float,4>{1,-1,0,0},"Negative derivative was confused with a sentinel");
 // Exact coefficient vectors from independently rounded JavaScript arithmetic.
 const std::array<std::array<std::uint32_t,4>,4> expected{{
  {0x3e4ccccdU,0,0,0},
  {0x3e4ccccdU,0xbe800000U,0x3fb33334U,0},
  {0x3e4ccccdU,0x3dccccc0U,0x3f6eeef0U,0},
  {0x3e4ccccdU,0xbe800000U,0x3feeeef0U,0xbf1f49f7U}}};
 for(unsigned mode=0;mode<4;++mode){
  const std::optional<float> left=(mode&1U)?std::optional<float>{-0.25F}:std::nullopt;
  const std::optional<float> right=(mode&2U)?std::optional<float>{1.5F}:std::nullopt;
  const auto fitted=gma2::make_effect_curve_pair(0.125F,0.875F,0.2F,0.8F,left,right);
  for(std::size_t i=0;i<4;++i)require(std::bit_cast<std::uint32_t>(fitted.coefficients[i])==expected[mode][i],"Two-point coefficient bit pattern mismatch");
  if(mode==0)continue; // Original's two-absent case deliberately does not meet end_value.
  const auto& c=fitted.coefficients;
  const float h=0.75F;
  near(((c[3]*h+c[2])*h+c[1])*h+c[0],0.8F);
  if(left)near(c[1],*left);
  if(right)near((3.0F*c[3]*h+2.0F*c[2])*h+c[1],*right);
 }
 const std::vector<Segment> fitted_segments{smooth};
 const auto table=gma2::build_effect_curve_table(fitted_segments);
 require(table.front()==0.0F&&table.back()==1.0F,"Fitted pair/table integration endpoints mismatch");
 for(std::size_t i=1;i<table.size();++i)require(table[i]>=table[i-1],"Fitted smoothstep is not monotonic");
 const auto epsilon=std::numeric_limits<float>::epsilon();
 for(float end:{0.0F,-1.0F,epsilon})rejects([&]{(void)gma2::make_effect_curve_pair(0,end,0,1);});
 (void)gma2::make_effect_curve_pair(0,std::nextafter(epsilon,1.0F),0,1);
 const auto nan=std::numeric_limits<float>::quiet_NaN(),inf=std::numeric_limits<float>::infinity();
 for(float invalid:{nan,inf,-inf}){
  rejects([&]{(void)gma2::make_effect_curve_pair(invalid,1,0,1);});
  rejects([&]{(void)gma2::make_effect_curve_pair(0,invalid,0,1);});
  rejects([&]{(void)gma2::make_effect_curve_pair(0,1,invalid,1);});
  rejects([&]{(void)gma2::make_effect_curve_pair(0,1,0,invalid);});
  rejects([&]{(void)gma2::make_effect_curve_pair(0,1,0,1,invalid,0);});
  rejects([&]{(void)gma2::make_effect_curve_pair(0,1,0,1,0,invalid);});
 }
 const auto maximum=std::numeric_limits<float>::max();
 rejects<std::overflow_error>([&]{(void)gma2::make_effect_curve_pair(0,1,maximum,-maximum,0,0);});
 rejects([&]{(void)gma2::make_effect_curve_pair(-maximum,maximum,0,1);});
}
}
int main(){try{
 test_pairs();
 const auto empty=gma2::build_effect_curve_table({});
 require(empty.size()==8192,"Effect sample count mismatch");
 for(float value:empty)require(value==0.0F,"Empty curve is not zero");
 const std::vector<Segment> ramp{{0.0F,{0.0F,1.0F,0.0F,0.0F}}};
 const auto linear=gma2::build_effect_curve_table(ramp);
 for(std::size_t i=0;i<linear.size();++i)require(linear[i]==static_cast<float>(i)/8191.0F,"Ramp/delimiter mismatch");
 require(linear.front()==0.0F&&linear.back()==1.0F,"Inclusive curve endpoints mismatch");
 const std::vector<Segment> clipped{{0.0F,{-0.5F,2.0F,0.0F,0.0F}}};
 const auto clip=gma2::build_effect_curve_table(clipped);
 require(clip.front()==0.0F&&clip.back()==1.0F,"Clipping mismatch");
 const std::vector<Segment> wrapped{{0.5F,{0.2F,0.5F,0.0F,0.0F}}};
 const auto periodic=gma2::build_effect_curve_table(wrapped);
 const auto held=gma2::build_effect_curve_table(wrapped,std::nullopt);
 near(periodic.front(),0.45F);near(periodic.back(),0.45F);near(held.front(),0.2F);
 const auto shorter_period=gma2::build_effect_curve_table(wrapped,0.5F);near(shorter_period.front(),0.2F);
 const std::vector<Segment> future{{2.0F,{0.3F,0.5F,0.0F,0.0F}}};
 near(gma2::build_effect_curve_table(future).front(),0.3F);
 const float boundary=4096.0F/8191.0F;
 const std::vector<Segment> duplicate{{0.0F,{0.1F,0,0,0}},{boundary,{0.2F,0,0,0}},{boundary,{0.9F,0,0,0}}};
 const auto stepped=gma2::build_effect_curve_table(duplicate);
 near(stepped[4095],0.1F);near(stepped[4096],0.9F);near(stepped.back(),0.9F);
 // Independent Math.fround reference vectors, not captured original runtime.
 const std::vector<Segment> cubic{{0.0F,{0.125F,-0.75F,2.25F,-1.375F}}};
 const auto curve=gma2::build_effect_curve_table(cubic);
 struct Golden{std::size_t index;std::uint32_t bits;};
 const Golden golden[]={{0,0x3e000000U},{1,0x3dffd003U},{127,0x3de94828U},{1024,0x3d827dfcU},
  {2048,0x3d6803c0U},{4095,0x3e0ff880U},{4096,0x3e100780U},{6144,0x3e7e0750U},{8190,0x3e800600U},{8191,0x3e800000U}};
 for(const auto& item:golden)require(std::bit_cast<std::uint32_t>(curve[item.index])==item.bits,"Binary32 cubic reference mismatch");
 for(unsigned variant=0;variant<12;++variant){
  std::vector<Segment> segments;
  for(unsigned i=0;i<8;++i)segments.push_back({static_cast<float>(i+1)/8.0F,
   {static_cast<float>((variant+i)%7)/8.0F,-0.5F,static_cast<float>(variant%4)/4.0F,-0.125F}});
  for(const auto period:{std::optional<float>{1.0F},std::optional<float>{}}){
   const auto result=gma2::build_effect_curve_table(segments,period);
   for(std::size_t i=0;i<result.size();++i)near(result[i],reference(segments,static_cast<float>(i)/8191.0F,period));
  }
 }
 const auto nan=std::numeric_limits<float>::quiet_NaN(),inf=std::numeric_limits<float>::infinity();
 for(float invalid:{nan,inf,-inf,0.0F,-1.0F})rejects([&]{(void)gma2::build_effect_curve_table(ramp,invalid);});
 rejects<std::length_error>([&]{(void)gma2::build_effect_curve_table(ramp,1.0F,0);});
 auto bad=duplicate;bad[1].start=-1.0F;rejects([&]{(void)gma2::build_effect_curve_table(bad);});
 for(float invalid:{nan,inf,-inf}){
  bad=ramp;bad[0].start=invalid;rejects([&]{(void)gma2::build_effect_curve_table(bad);});
  for(std::size_t i=0;i<4;++i){bad=ramp;bad[0].coefficients[i]=invalid;rejects([&]{(void)gma2::build_effect_curve_table(bad);});}
 }
 const auto maximum=std::numeric_limits<float>::max();
 const std::vector<Segment> overflowing{{0.0F,{maximum,maximum,maximum,maximum}}};
 require(gma2::build_effect_curve_table(overflowing).back()==1.0F,"Positive overflow did not saturate");
 std::cout<<"Effect curve tests passed: two-point fitting/derivatives and binary32 coefficients, 8192 inclusive samples, clipping, period/hold, duplicate boundaries, independent sweep and invalid inputs\n";
 return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
