// Native scalar libm bridge. Not an original-runtime numerical equivalence oracle.
#include <math.h>
#include <unistd.h>
#define MS __attribute__((ms_abi))
double MS probe_sin(double x){return sin(x);}
double MS probe_cos(double x){return cos(x);}
float MS probe_sinf(float x){return sinf(x);}
float MS probe_cosf(float x){return cosf(x);}
double MS probe_tan(double x){return tan(x);}
float MS probe_tanf(float x){return tanf(x);}
double MS probe_asin(double x){return asin(x);}
float MS probe_asinf(float x){return asinf(x);}
double MS probe_acos(double x){return acos(x);}
float MS probe_acosf(float x){return acosf(x);}
double MS probe_atan(double x){return atan(x);}
float MS probe_atanf(float x){return atanf(x);}
double MS probe_atan2(double y,double x){return atan2(y,x);}
float MS probe_atan2f(float y,float x){return atan2f(y,x);}
double MS probe_sinh(double x){return sinh(x);}
double MS probe_cosh(double x){return cosh(x);}
double MS probe_tanh(double x){return tanh(x);}
double MS probe_exp(double x){return exp(x);}
double MS probe_log(double x){return log(x);}
double MS probe_log10(double x){return log10(x);}
float MS probe_logf(float x){return logf(x);}
double MS probe_pow(double x,double y){return pow(x,y);}
float MS probe_powf(float x,float y){return powf(x,y);}
double MS probe_sqrt(double x){return sqrt(x);}
float MS probe_sqrtf(float x){return sqrtf(x);}
double MS probe_fmod(double x,double y){return fmod(x,y);}
float MS probe_fmodf(float x,float y){return fmodf(x,y);}
double MS probe_floor(double x){return floor(x);}
float MS probe_floorf(float x){return floorf(x);}
double MS probe_ceil(double x){return ceil(x);}
float MS probe_ceilf(float x){return ceilf(x);}
double MS probe_ldexp(double x,int e){return ldexp(x,e);}
double MS probe_frexp(double x,int *e){return frexp(x,e);}
double MS probe_modf(double x,double *i){return modf(x,i);}
// UCRT-only hook: the process-wide math error handler. This experiment installs
// no handler and reports "no handler" so the caller cannot believe a Windows
// matherr callback is active. Callers that need it must be handled explicitly.
int MS probe_setusermatherr(void *handler){return handler==0;}
int probe_math_selftest(void){
  double (MS *volatile sine)(double)=probe_sin;
  double (MS *volatile cosine)(double)=probe_cos;
  float (MS *volatile sine_f)(float)=probe_sinf;
  float (MS *volatile cosine_f)(float)=probe_cosf;
  double (MS *volatile pw)(double,double)=probe_pow;
  float (MS *volatile pfw)(float,float)=probe_powf;
  double (MS *volatile root)(double)=probe_sqrt;
  double (MS *volatile rem)(double,double)=probe_fmod;
  double (MS *volatile lg)(double)=probe_log;
  double (MS *volatile ld)(double,int)=probe_ldexp;
  double (MS *volatile fx)(double,int*)=probe_frexp;
  double (MS *volatile mf)(double,double*)=probe_modf;
  float (MS *volatile lgf)(float)=probe_logf;
  double (MS *volatile fl)(double)=probe_floor;
  double (MS *volatile cl)(double)=probe_ceil;
  if(sine(0.0)!=0.0||cosine(0.0)!=1.0||sine_f(0.0f)!=0.0f||cosine_f(0.0f)!=1.0f)return 83;
  if(fabsf(sine_f(0.5f)-0.47942554f)>1e-7f||fabsf(cosine_f(0.5f)-0.87758256f)>1e-7f)return 83;
  if(fabs(sine(0.5)-0.479425538604203)>1e-15)return 83;
  if(fabs(cosine(0.5)-0.8775825618903728)>1e-15)return 83;
  if(fabs(sine(-0.5)+sine(0.5))>1e-15)return 83;
  if(fabs(pw(2.0,10.0)-1024.0)>1e-12||fabsf(pfw(2.0f,10.0f)-1024.0f)>1e-3f)return 83;
  if(root(2.0)!=sqrt(2.0)||rem(7.5,2.0)!=1.5)return 83;
  if(lg(2.718281828459045)!=1.0||ld(1.0,10)!=1024.0||fabsf(lgf(1.0f))>1e-7f)return 83;
  int e=0;if(fx(8.0,&e)!=0.5||e!=4)return 83;
  double ip=0;if(mf(-3.25,&ip)!=-0.25||ip!=-3.0)return 83;
  if(fl(2.9)!=2.0||cl(2.1)!=3.0)return 83;
  if(probe_setusermatherr((void*)1)!=0||probe_setusermatherr(0)!=1)return 83;
  static const char message[]="Native scalar libm MS-ABI bridge tests passed; not an original-runtime oracle.\n";
  (void)write(2,message,sizeof(message)-1);return 0;
}
