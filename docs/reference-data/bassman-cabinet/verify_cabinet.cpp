#include "dsp/convolver/Tweed4x10Cabinet.h"
#include <array>
#include <fstream>
#include <cstring>
#include <iostream>
#include <cmath>
using Cab=dsp::convolver::Tweed4x10Cabinet;
int main(){int fail=0;
 for(int rate:{44100,48000,96000}){
  std::array<float,Cab::capacity>a{},b{};
  auto n=Cab::generate(rate,a.data()),m=Cab::generate(rate,b.data());
  bool deterministic=n==m&&std::memcmp(a.data(),b.data(),n*sizeof(float))==0;
  if(!deterministic||n==0||n>Cab::capacity)++fail;
  for(size_t i=0;i<n;++i)if(!std::isfinite(a[i]))++fail;
  std::ofstream file("work/bassman-20261101/cabinet/ir-"+std::to_string(rate)+".f32",std::ios::binary);file.write(reinterpret_cast<const char*>(a.data()),n*sizeof(float));
  std::cout<<rate<<" samples "<<n<<" deterministic "<<deterministic<<std::endl;
 }
 return fail?1:0;
}
