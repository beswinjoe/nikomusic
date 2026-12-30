/*
 * Ported from Orchard (https://github.com/SFG5453/Orchard), whose native STFT
 * front end this file is adapted from almost unchanged.
 *
 * Copyright (C) 2026 SFG545 (original Orchard implementation)
 * Copyright (C) 2026 Kushagra Singh (NikoMusic adaptation)
 *
 * Orchard's original source is licensed under the GNU Affero General Public
 * License, version 3 or later. Per AGPLv3 section 13, this file is combined
 * here into NikoMusic -- a work licensed under the GNU General Public
 * License, version 3 or later -- and remains itself governed by the AGPLv3
 * as part of that combination.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU Affero
 * General Public License for more details.
 *
 * You should have received a copy of the GNU Affero General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

#include "fft_plan.h"
#include "vocal_spectrogram.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <vector>

namespace nikomusic::smart {
namespace {

constexpr double kPi = 3.14159265358979323846;

// Periodic Hann, matching torch.hann_window(periodic=True) -- the divisor is
// the window length, not length - 1. transforms.py's TorchSTFT uses this via
// `nn.Parameter(torch.hann_window(n_fft))`.
std::vector<double> HannWindow(size_t size) {
  std::vector<double> window(size);
  for (size_t index = 0; index < size; ++index) {
    window[index] = 0.5 - 0.5 * std::cos(2.0 * kPi * static_cast<double>(index) / size);
  }
  return window;
}

size_t FrameCount(const std::vector<std::vector<float>>& channels, double sample_rate) {
  if (!std::isfinite(sample_rate) || std::abs(sample_rate - kVocalSpectrogramSampleRate) > 1.0 ||
      channels.size() != kVocalSpectrogramChannels ||
      channels[0].size() != channels[1].size() ||
      channels[0].size() <= kVocalSpectrogramFft / 2 + 1) return 0;
  return channels[0].size() / kVocalSpectrogramHop + 1;
}

}  // namespace

size_t WriteVocalSpectrogram(
  const std::vector<std::vector<float>>& channels, double sample_rate,
  float* output, size_t capacity_floats, size_t stride
) {
  const size_t frames = FrameCount(channels, sample_rate);
  constexpr size_t rows = kVocalSpectrogramChannels * kVocalSpectrogramBins;
  if (!output || !frames || frames > stride || stride > capacity_floats / rows) return 0;
  if (frames < stride) {
    for (size_t row = 0; row < rows; ++row) {
      std::fill(output + row * stride + frames, output + (row + 1) * stride, 0.f);
    }
  }
  const size_t input_length = channels.front().size();

  // torch.stft(center=True, pad_mode="reflect") centres frame f on sample
  // f * hop, matching the mel front end's identical padding.
  const size_t pad = kVocalSpectrogramFft / 2;
  static const auto window = HannWindow(kVocalSpectrogramFft);

  static const FftPlan fft(kVocalSpectrogramFft);
  std::vector<std::complex<double>> spectrum(kVocalSpectrogramFft);
  for (size_t channel = 0; channel < kVocalSpectrogramChannels; ++channel) {
    const auto& source = channels[channel];
    for (size_t frame = 0; frame < frames; ++frame) {
      const size_t start = frame * kVocalSpectrogramHop;
      // Only boundary windows need reflection. Interior frames can read
      // directly from the original PCM with no padded copy of either channel.
      if (start >= pad && start + pad <= input_length) {
        const float* samples = source.data() + (start - pad);
        for (size_t i = 0; i < kVocalSpectrogramFft; ++i) {
          spectrum[i] = {samples[i] * window[i], 0.0};
        }
      } else {
        for (size_t i = 0; i < kVocalSpectrogramFft; ++i) {
          const size_t pos = start + i;
          size_t sample = pos < pad ? pad - pos : pos - pad;
          if (sample >= input_length) sample = input_length - 2 - (sample - input_length);
          spectrum[i] = {source[sample] * window[i], 0.0};
        }
      }
      fft.transform(spectrum);

      // torch.stft is called with normalized=False: the raw DFT magnitude,
      // with no additional 1/sqrt(win_length) scaling. That is the one
      // difference from the Beat This mel front end's `normalized=True`
      // convention, and getting it backwards would feed the model a
      // spectrogram scaled by sqrt(4096) ~= 64x too loud.
      //
      // Written bin-major (stride includes any model padding),
      // to land directly in the [channel][bin][frame] layout the ONNX tensor
      // needs; the FFT still produces one whole frame's bins at a time, only
      // where each one is stored differs.
      const size_t channel_base = channel * kVocalSpectrogramBins * stride;
      for (size_t bin = 0; bin < kVocalSpectrogramBins; ++bin) {
        output[channel_base + bin * stride + frame] =
          static_cast<float>(std::abs(spectrum[bin]));
      }
    }
  }
  return frames;
}

VocalSpectrogram ComputeVocalSpectrogram(
  const std::vector<std::vector<float>>& channels, double sample_rate
) {
  VocalSpectrogram result;
  result.frames = FrameCount(channels, sample_rate);
  if (!result.frames) return result;
  result.values.resize(kVocalSpectrogramChannels * result.frames * kVocalSpectrogramBins);
  WriteVocalSpectrogram(channels, sample_rate, result.values.data(), result.values.size(), result.frames);
  return result;
}

}  // namespace nikomusic::smart
