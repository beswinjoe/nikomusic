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

#pragma once

#include <cassert>
#include <complex>
#include <utility>
#include <vector>

namespace nikomusic::smart {

// All windows in an analysis use the same radix-2 transform. Store the
// permutation and stage weights once, in the same arithmetic order as the
// original per-window recurrence. Only the caller's frame is mutable.
class FftPlan {
 public:
  explicit FftPlan(size_t size) : weights_(size) {
    assert(size && (size & (size - 1)) == 0);
    for (size_t index = 1, swapped = 0; index < size; ++index) {
      size_t bit = size >> 1;
      for (; swapped & bit; bit >>= 1) swapped ^= bit;
      swapped ^= bit;
      if (index < swapped) swaps_.emplace_back(index, swapped);
    }
    constexpr double pi = 3.14159265358979323846;
    for (size_t half = 1; half < size; half *= 2) {
      const auto root = std::polar(1.0, -2.0 * pi / (2 * half));
      std::complex<double> weight(1, 0);
      for (size_t i = 0; i < half; ++i) {
        weights_[half + i] = weight;
        weight *= root;
      }
    }
  }

  void transform(std::vector<std::complex<double>>& values) const {
    assert(values.size() == weights_.size());
    for (const auto& [i, j] : swaps_) std::swap(values[i], values[j]);
    for (size_t half = 1; half < values.size(); half *= 2) {
      for (size_t start = 0; start < values.size(); start += 2 * half) {
        for (size_t i = 0; i < half; ++i) {
          const auto even = values[start + i];
          const auto odd = values[start + i + half] * weights_[half + i];
          values[start + i] = even + odd;
          values[start + i + half] = even - odd;
        }
      }
    }
  }

 private:
  std::vector<std::complex<double>> weights_;
  std::vector<std::pair<size_t, size_t>> swaps_;
};

}  // namespace nikomusic::smart
