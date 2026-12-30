/*
 * Ported from Orchard (https://github.com/SFG5453/Orchard).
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

// JNI bridge to the vocal-separation front end.
//
// Unlike the mel front end this one is stereo and linear-frequency, because
// that is what open-unmix was trained on. The layout it produces is bin-major
// rather than frame-major specifically so it matches the model's tensor shape
// [1, 2, bins, frames] with no transpose on the Kotlin side.

#include <jni.h>

#include <cstdint>
#include <vector>

#include "analyzer/vocal_spectrogram.h"

extern "C" {

// The model consumes a native-order direct buffer with a fixed bin stride.
// Never hold a Java array pinned while running the FFT.
JNIEXPORT jint JNICALL
Java_com_music_nikomusic_playback_smart_VocalSpectrogram_nativeWrite(
    JNIEnv* env, jclass, jfloatArray left, jfloatArray right,
    jobject destination, jint stride) {
  using namespace nikomusic::smart;
  if (!left || !right || !destination || stride <= 0) return 0;
  const jsize count = env->GetArrayLength(left);
  if (count != env->GetArrayLength(right) || count <= 0 ||
      count / kVocalSpectrogramHop >= static_cast<size_t>(stride)) return 0;
  const jlong bytes = env->GetDirectBufferCapacity(destination);
  auto* output = static_cast<float*>(env->GetDirectBufferAddress(destination));
  if (bytes <= 0 || !output || reinterpret_cast<uintptr_t>(output) % alignof(float)) return 0;
  std::vector<std::vector<float>> channels(2);
  channels[0].resize(count);
  channels[1].resize(count);
  env->GetFloatArrayRegion(left, 0, count, channels[0].data());
  if (env->ExceptionCheck()) return 0;
  env->GetFloatArrayRegion(right, 0, count, channels[1].data());
  if (env->ExceptionCheck()) return 0;
  return static_cast<jint>(WriteVocalSpectrogram(
      channels, kVocalSpectrogramSampleRate, output,
      static_cast<size_t>(bytes) / sizeof(float), static_cast<size_t>(stride)));
}

// Takes the two channels as separate arrays rather than one interleaved one,
// mirroring the planar layout the front end wants and avoiding a deinterleave
// on either side of the boundary.
JNIEXPORT jfloatArray JNICALL
Java_com_music_nikomusic_playback_smart_VocalSpectrogram_nativeCompute(
    JNIEnv* env,
    jclass /* clazz */,
    jfloatArray left,
    jfloatArray right,
    jdouble sample_rate) {
  const jsize left_count = env->GetArrayLength(left);
  const jsize right_count = env->GetArrayLength(right);

  std::vector<std::vector<float>> channels(2);
  channels[0].resize(static_cast<size_t>(left_count));
  channels[1].resize(static_cast<size_t>(right_count));
  if (left_count > 0) env->GetFloatArrayRegion(left, 0, left_count, channels[0].data());
  if (right_count > 0) env->GetFloatArrayRegion(right, 0, right_count, channels[1].data());

  const nikomusic::smart::VocalSpectrogram spectrogram =
      nikomusic::smart::ComputeVocalSpectrogram(channels, sample_rate);

  const jsize produced = static_cast<jsize>(spectrogram.values.size());
  jfloatArray result = env->NewFloatArray(produced);
  if (result == nullptr) return nullptr;
  if (produced > 0) {
    env->SetFloatArrayRegion(result, 0, produced, spectrogram.values.data());
  }
  return result;
}

JNIEXPORT jint JNICALL
Java_com_music_nikomusic_playback_smart_VocalSpectrogram_nativeBins(
    JNIEnv* /* env */, jclass /* clazz */) {
  return static_cast<jint>(nikomusic::smart::kVocalSpectrogramBins);
}

JNIEXPORT jdouble JNICALL
Java_com_music_nikomusic_playback_smart_VocalSpectrogram_nativeSampleRate(
    JNIEnv* /* env */, jclass /* clazz */) {
  return nikomusic::smart::kVocalSpectrogramSampleRate;
}

JNIEXPORT jint JNICALL
Java_com_music_nikomusic_playback_smart_VocalSpectrogram_nativeHop(
    JNIEnv* /* env */, jclass /* clazz */) {
  return static_cast<jint>(nikomusic::smart::kVocalSpectrogramHop);
}

JNIEXPORT jint JNICALL
Java_com_music_nikomusic_playback_smart_VocalSpectrogram_nativeFftSize(
    JNIEnv* /* env */, jclass /* clazz */) {
  return static_cast<jint>(nikomusic::smart::kVocalSpectrogramFft);
}

}  // extern "C"
