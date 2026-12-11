/*
 * File:        main.cpp
 * Module:      reference_demod
 * Purpose:     Command line of the reference IEC 60857/60856 demodulator
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 * SPDX-FileCopyrightText: 2026 Simon Inns
 */

#include <algorithm>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "audio_demodulator.h"
#include "file_io.h"
#include "laservision_standard.h"
#include "readout_inverse.h"
#include "video_demodulator.h"
#include "worker_pool.h"

#if defined(__GLIBC__)
#include <malloc.h>
#endif

namespace reference_demod {
namespace {

constexpr const char* kUsage =
    "Reference IEC 60857 (NTSC) and IEC 60856 (PAL) demodulator for ld-creator "
    "RF.\n"
    "\n"
    "  reference-demod <rf> <truth.cvbs> <out.cvbs> [--playback-equaliser]\n"
    "                  [--mtf <resolved project>] [--threads N]\n"
    "      Video: every whole frame of the RF to CVBS_S16_4FSC; the standard "
    "is\n"
    "      the truth's (its .meta, which is copied).\n"
    "  reference-demod audio <rf> <resolved project> <out.wav> [--deviation "
    "<out.f64>]\n"
    "                  [--threads N]\n"
    "      Analogue audio: channels I and II as a 32-bit float WAV on the "
    "run's\n"
    "      WAV grid; --deviation also writes the deviation before de-emphasis "
    "(Hz)\n"
    "      as raw float64 pairs on the same grid.\n"
    "  reference-demod block --standard ntsc|pal --rate <Hz> [--gain "
    "<complex128>]\n"
    "                  [--pit-train] <in.f64> <out.f64>\n"
    "      One block: raw float64 RF to the video (before de-emphasis) as raw\n"
    "      float64; --gain holds the inverse readout at the block's n/2 + 1 "
    "rfft\n"
    "      frequencies.\n"
    "\n"
    "--threads N: frames or audio blocks decoded at once (default: the\n"
    "hardware's threads, at most 4). The output does not depend on it.\n";

// At most this many threads by default: each thread's PAL frame decode holds
// about 0.75 GB, and the decode is memory-bandwidth bound (100 PAL frames
// with the inverse readout: 82 s on 4 threads, 67 s on 8, 63 s on 12).
constexpr unsigned kDefaultThreadCap = 4;
// Frames decoded per batch, per thread, before the batch is written in order.
constexpr std::size_t kFramesPerThreadBatch = 2;

struct Arguments {
  std::vector<std::string> positional;
  bool playback_equaliser = false;
  bool pit_train = false;
  std::optional<std::filesystem::path> mtf;
  std::optional<std::filesystem::path> deviation;
  std::optional<std::filesystem::path> gain;
  std::optional<std::string> standard;
  std::optional<double> rate_hz;
  unsigned threads = 0;
};

unsigned ParseThreads(const std::string& text) {
  std::size_t used = 0;
  const std::int64_t value = std::stoll(text, &used);
  if (used != text.size() || value < 0 || value > 1024) {
    throw std::invalid_argument("--threads takes 0 to 1024");
  }
  return static_cast<unsigned>(value);
}

Arguments Parse(const std::vector<std::string>& args) {
  Arguments a;
  for (std::size_t i = 0; i < args.size(); ++i) {
    const std::string& arg = args[i];
    const auto value = [&]() -> const std::string& {
      if (i + 1 >= args.size()) {
        throw std::invalid_argument(arg + " needs a value");
      }
      return args[++i];
    };
    if (arg == "--playback-equaliser") {
      a.playback_equaliser = true;
    } else if (arg == "--pit-train") {
      a.pit_train = true;
    } else if (arg == "--mtf") {
      a.mtf = value();
    } else if (arg == "--deviation") {
      a.deviation = value();
    } else if (arg == "--gain") {
      a.gain = value();
    } else if (arg == "--standard") {
      a.standard = value();
    } else if (arg == "--rate") {
      std::size_t used = 0;
      const std::string& text = value();
      a.rate_hz = std::stod(text, &used);
      if (used != text.size() || !(*a.rate_hz > 0)) {
        throw std::invalid_argument("--rate takes a positive number of Hz");
      }
    } else if (arg == "--threads") {
      a.threads = ParseThreads(value());
    } else if (arg.starts_with("--")) {
      throw std::invalid_argument("unknown option " + arg);
    } else {
      a.positional.push_back(arg);
    }
  }
  return a;
}

unsigned ThreadCount(unsigned requested) {
  if (requested > 0) {
    return requested;
  }
  return std::clamp(std::thread::hardware_concurrency(), 1U, kDefaultThreadCap);
}

int VideoMain(const Arguments& a) {
  if (a.positional.size() != 3) {
    throw std::invalid_argument("video takes <rf> <truth.cvbs> <out.cvbs>");
  }
  const std::filesystem::path rf_path = a.positional[0];
  const std::filesystem::path truth = a.positional[1];
  const std::filesystem::path output = a.positional[2];
  const Standard& standard = StandardNamed(CvbsPreset(truth));
  const std::vector<std::int16_t> rf = ReadRfWords(rf_path);
  std::optional<ReadoutInverse> readout;
  if (a.mtf) {
    readout.emplace(ReadText(*a.mtf), standard);
  }
  const std::int64_t frames = FrameCount(rf.size(), standard);
  const unsigned threads = ThreadCount(a.threads);
  std::ofstream out(output, std::ios::binary);
  if (!out) {
    throw std::runtime_error(output.string() + ": cannot write");
  }
  const std::size_t batch = threads * kFramesPerThreadBatch;
  std::vector<std::vector<std::int16_t>> words(batch);
  for (std::int64_t first = 0; first < frames;
       first += static_cast<std::int64_t>(batch)) {
    const std::size_t count =
        std::min<std::size_t>(batch, static_cast<std::size_t>(frames - first));
    ForEachIndex(threads, count, [&](std::size_t i) {
      const std::vector<double> level = DecodeFrame(
          rf, first + static_cast<std::int64_t>(i), a.playback_equaliser,
          readout ? &*readout : nullptr, standard);
      words[i] = CvbsWords(level, standard);
    });
    for (std::size_t i = 0; i < count; ++i) {
      AppendWords(out, words[i]);
    }
  }
  out.close();
  std::filesystem::path meta_in = truth;
  meta_in.replace_extension(".meta");
  std::filesystem::path meta_out = output;
  meta_out.replace_extension(".meta");
  std::filesystem::copy_file(meta_in, meta_out,
                             std::filesystem::copy_options::overwrite_existing);
  std::cout << frames << " frames → " << output.string() << "\n";
  return 0;
}

int AudioMain(const Arguments& a) {
  if (a.positional.size() != 3) {
    throw std::invalid_argument(
        "audio takes <rf> <resolved project> <out.wav>");
  }
  const std::filesystem::path rf_path = a.positional[0];
  const std::string text = ReadText(a.positional[1]);
  const std::filesystem::path output = a.positional[2];
  const auto first_frame = BlockKey(text, "input", "first_frame");
  const auto profile = BlockKey(text, "rf_capture", "profile");
  if (!first_frame || !profile ||
      !std::all_of(first_frame->begin(), first_frame->end(), ::isdigit)) {
    throw std::runtime_error(
        "resolved project: no input.first_frame or rf_capture.profile");
  }
  // The run's standard is the resolved project's `video_standard` (NTSC by
  // default).
  const auto name = IndentedKey(text, "video_standard");
  const Standard& standard = name ? StandardNamed(*name) : Ntsc();
  const std::vector<double> rf = RfLevels(ReadRfWords(rf_path), *profile);
  const AudioDecode decode = DemodulateAudio(rf, std::stoll(*first_frame),
                                             standard, ThreadCount(a.threads));
  // Silent before the run, so sample m of the output is the truth WAV's sample
  // m.
  const auto prefixed = [&](const std::vector<double>& channel) {
    std::vector<double> v(static_cast<std::size_t>(decode.m0), 0.0);
    v.insert(v.end(), channel.begin(), channel.end());
    return v;
  };
  const std::vector<std::vector<double>> audio = {prefixed(decode.audio[0]),
                                                  prefixed(decode.audio[1])};
  WriteWavFloat32(output, audio, kAudioRateHz);
  if (a.deviation) {
    const std::vector<std::vector<double>> deviation = {
        prefixed(decode.deviation[0]), prefixed(decode.deviation[1])};
    WriteFloat64(*a.deviation, deviation);
  }
  std::cout << decode.audio[0].size() << " samples from WAV sample "
            << decode.m0 << " → " << output.string() << "\n";
  return 0;
}

int BlockMain(const Arguments& a) {
  if (a.positional.size() != 2 || !a.standard || !a.rate_hz) {
    throw std::invalid_argument(
        "block takes --standard ntsc|pal --rate <Hz> <in.f64> <out.f64>");
  }
  const std::vector<double> rf = ReadFloat64(a.positional[0]);
  std::vector<std::complex<double>> gain;
  if (a.gain) {
    gain = ReadComplex128(*a.gain);
  }
  const std::vector<double> video =
      Demodulate(rf, *a.rate_hz, gain, StandardNamed(*a.standard), a.pit_train);
  const std::vector<std::vector<double>> channels = {video};
  WriteFloat64(a.positional[1], channels);
  return 0;
}

int Run(const std::vector<std::string>& args) {
  if (args.empty() || args[0] == "--help" || args[0] == "-h") {
    std::cout << kUsage;
    return args.empty() ? 2 : 0;
  }
  if (args[0] == "audio") {
    return AudioMain(Parse({args.begin() + 1, args.end()}));
  }
  if (args[0] == "block") {
    return BlockMain(Parse({args.begin() + 1, args.end()}));
  }
  return VideoMain(Parse(args));
}

}  // namespace
}  // namespace reference_demod

namespace {

// A frame's arrays are tens of MB each, and glibc maps any block past its
// threshold afresh and unmaps it on free: every temporary is then page-faulted
// in and zeroed by the kernel, and each unmap interrupts the other threads.
// Kept on the heap and not trimmed, the blocks are reused (100 PAL frames: the
// page faults fall from 159 M to 23 M).
void KeepLargeBlocks() {
#if defined(__GLIBC__)
  // glibc's largest mmap threshold on 64-bit, 32 MiB.
  constexpr int kMmapThresholdBytes = 32 * 1024 * 1024;
  constexpr int kNeverTrim = -1;
  mallopt(M_MMAP_THRESHOLD, kMmapThresholdBytes);
  mallopt(M_TRIM_THRESHOLD, kNeverTrim);
#endif
}

}  // namespace

int main(int argc, char** argv) {
  KeepLargeBlocks();
  try {
    return reference_demod::Run(
        std::vector<std::string>(argv + 1, argv + argc));
  } catch (const std::exception& e) {
    std::cerr << "reference-demod: " << e.what() << "\n";
    return 1;
  }
}
