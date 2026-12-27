// Compiled by check.py only, never linked. Pulls in every amp and pedal, plus one planted
// fault that proves the analysis is active: check.py fails when it is not reported.
#include "dsp/circuits/PedalRig.h"
#include "dsp/circuits/RigManager.h"

#include <vector>

using namespace dsp::circuits;

void realtimeRigStereo(RigManager& rig, const float* in, float* l, float* r, std::size_t n) noexcept [[clang::nonblocking]] {
    rig.processBlockStereo(in, l, r, n);
}
void realtimeRigMono(RigManager& rig, float* io, std::size_t n) noexcept [[clang::nonblocking]] { rig.processBlock(io, n); }
void realtimePedals(PedalRig& rig, float* io, std::size_t n) noexcept [[clang::nonblocking]] { rig.processBlock(io, n); }

void plantedFault(std::vector<float>& v) noexcept [[clang::nonblocking]] { v.push_back(1.0f); }
