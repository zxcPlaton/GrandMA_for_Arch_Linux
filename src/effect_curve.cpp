#include "gma2/effect_curve.hpp"
#include <cmath>
#include <limits>
#include <stdexcept>
namespace gma2 {
namespace {
static_assert(std::numeric_limits<float>::is_iec559&&sizeof(float)==4,
 "Recovered effect math requires IEEE-754 binary32");
void validate(std::span<const EffectCurveSegment> segments,std::optional<float> period,std::size_t limit){
 if(segments.size()>limit)throw std::length_error("Effect curve exceeds segment limit");
 if(period&&(!std::isfinite(*period)||*period<=0.0F))throw std::invalid_argument("Invalid effect curve period");
 for(std::size_t i=0;i<segments.size();++i){
  if(!std::isfinite(segments[i].start)||(i!=0&&segments[i].start<segments[i-1].start))
   throw std::invalid_argument("Effect curve starts must be finite and nondecreasing");
  for(float coefficient:segments[i].coefficients)if(!std::isfinite(coefficient))
   throw std::invalid_argument("Effect curve coefficients must be finite");
 }
}
float sample(std::span<const EffectCurveSegment> segments,float phase,std::optional<float> period){
 if(segments.empty())return 0.0F;
 std::size_t low=0,high=segments.size();
 while(low<high){
  const auto middle=low+(high-low)/2;
  if(phase<segments[middle].start)high=middle;
  else low=middle+1;
 }
 const EffectCurveSegment* selected=nullptr;
 if(low!=0)selected=&segments[low-1];
 else if(period){selected=&segments.back();phase=phase+*period;}
 else selected=&segments.front();
 float value=selected->coefficients[0];
 if(selected->start<=phase){
  const float offset=phase-selected->start;
  // Keep each binary32 multiply/add separate, as in the recovered SSE code.
  // The target must compile with FP contraction/fast-math disabled.
  const float quadratic=offset*selected->coefficients[3]+selected->coefficients[2];
  const float linear=quadratic*offset+selected->coefficients[1];
  value=linear*offset+selected->coefficients[0];
 }
 if(std::isnan(value))throw std::overflow_error("Effect polynomial produced NaN");
 if(value<0.0F)return 0.0F;
 if(value>1.0F)return 1.0F;
 return value;
}
}
EffectCurveSegment make_effect_curve_pair(float start,float end,float start_value,float end_value,std::optional<float> start_slope,std::optional<float> end_slope){
 if(!std::isfinite(start)||!std::isfinite(end)||!std::isfinite(start_value)||!std::isfinite(end_value)||
    (start_slope&&!std::isfinite(*start_slope))||(end_slope&&!std::isfinite(*end_slope)))
  throw std::invalid_argument("Effect point values and derivatives must be finite");
 const float duration=end-start;
 if(!std::isfinite(duration)||duration<=std::numeric_limits<float>::epsilon())
  throw std::invalid_argument("Effect point interval must exceed binary32 epsilon");
 EffectCurveSegment result{start,{start_value,0.0F,0.0F,0.0F}};
 auto& c=result.coefficients;
 if(start_slope){
  c[1]=*start_slope;
  if(end_slope){
   const float squared=duration*duration;
   const float denominator=(squared*duration)*-0.5F;
   const float difference=end_value-start_value;
   const float left_contribution=(*start_slope*0.5F)*duration;
   const float right_contribution=(*end_slope*0.5F)*duration;
   c[3]=((difference-left_contribution)-right_contribution)/denominator;
   c[2]=((*end_slope-*start_slope)-(c[3]*3.0F)*squared)/(duration+duration);
  }else{
   c[2]=((end_value-duration*(*start_slope))-start_value)/(duration*duration);
  }
 }else if(end_slope){
  c[2]=((duration*(*end_slope)+start_value)-end_value)/(duration*duration);
  c[1]=*end_slope-(c[2]+c[2])*duration;
 }
 // Both sentinel derivatives intentionally leave a constant in the original's
 // nondegenerate branch. Do not silently substitute a generic Hermite policy.
 for(float coefficient:c)if(!std::isfinite(coefficient))
  throw std::overflow_error("Effect point fitting produced a nonfinite coefficient");
 return result;
}
EffectCurveTable build_effect_curve_table(std::span<const EffectCurveSegment> segments,std::optional<float> period,std::size_t max_segments){
 validate(segments,period,max_segments);
 EffectCurveTable result{};
 for(std::size_t i=0;i<result.size();++i){
  const float phase=static_cast<float>(i)/8191.0F;
  result[i]=sample(segments,phase,period);
 }
 return result;
}
}
