// Native scalar libm bridge. Not an original-runtime numerical equivalence oracle.
#include <math.h>
#include <unistd.h>
#define MS __attribute__((ms_abi))
double MS probe_sin(double x){return sin(x);}
double MS probe_cos(double x){return cos(x);}
float MS probe_sinf(float x){return sinf(x);}
float MS probe_cosf(float x){return cosf(x);}
int probe_math_selftest(void){
  double (MS *volatile sine)(double)=probe_sin;
  double (MS *volatile cosine)(double)=probe_cos;
  float (MS *volatile sine_f)(float)=probe_sinf;
  float (MS *volatile cosine_f)(float)=probe_cosf;
  if(sine(0.0)!=0.0||cosine(0.0)!=1.0||sine_f(0.0f)!=0.0f||cosine_f(0.0f)!=1.0f)return 83;
  if(fabsf(sine_f(0.5f)-0.47942554f)>1e-7f||fabsf(cosine_f(0.5f)-0.87758256f)>1e-7f)return 83;
  if(fabs(sine(0.5)-0.479425538604203)>1e-15)return 83;
  if(fabs(cosine(0.5)-0.8775825618903728)>1e-15)return 83;
  if(fabs(sine(-0.5)+sine(0.5))>1e-15)return 83;
  static const char message[]="Native scalar libm MS-ABI bridge tests passed; not an original-runtime oracle.\n";
  (void)write(2,message,sizeof(message)-1);return 0;
}
