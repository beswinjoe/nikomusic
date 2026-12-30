// Standalone C++17 test. Link with vocal_spectrogram.cpp.
#include "../vocal_spectrogram.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>

using namespace nikomusic::smart;
using Channels = std::vector<std::vector<float>>;

#ifdef COMPARE_ORIGINAL
namespace nikomusic::smart {
VocalSpectrogram OriginalSpectrogram(const Channels&, double);
}
#else
#define OriginalSpectrogram ComputeVocalSpectrogram
#endif

int main() {
  constexpr size_t rows = kVocalSpectrogramChannels * kVocalSpectrogramBins;
  for (size_t samples : {2049, 2050, 3072, 4095, 44100, 980992}) {
    Channels pcm(2, std::vector<float>(samples));
    for (size_t i = 0; i < samples; ++i) {
      pcm[0][i] = std::sin(i * 0.015);
      pcm[1][i] = std::cos(i * 0.031);
    }
    const auto reference = OriginalSpectrogram(pcm, 44100);
    const size_t frames = reference.frames;
    const size_t stride = frames + 2;
    const size_t count = rows * stride;
    std::vector<float> out(count + 1, -1);
    assert(!WriteVocalSpectrogram(pcm, 48000, out.data(), count, stride));
    assert(!WriteVocalSpectrogram(pcm, 44100, out.data(), count - 1, stride));
    if (frames) assert(!WriteVocalSpectrogram(pcm, 44100, out.data(), count, frames - 1));
    assert(out[0] == -1);
    const auto written = WriteVocalSpectrogram(pcm, 44100, out.data(), count, stride);
    assert(written == frames && out[count] == -1);
    if (!frames) { assert(samples == 2049); continue; }
    for (size_t row = 0; row < rows; ++row) {
      for (size_t f = 0; f < stride; ++f) {
        const float expected = f < frames ? reference.values[row * frames + f] : 0;
        assert(out[row * stride + f] == expected);
      }
    }
    std::printf("PASS %zu samples, %zu frames, %zu checked values\n", samples, frames, count);
  }
}
