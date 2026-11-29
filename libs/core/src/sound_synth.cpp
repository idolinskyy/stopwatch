#include "core/sound_synth.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace sw::core {

namespace {

constexpr double kTwoPi = 2.0 * std::numbers::pi_v<double>;

void append_u16_le(std::vector<std::uint8_t> &buf, std::uint16_t val) {
  buf.push_back(static_cast<std::uint8_t>(val & 0xFFU));
  buf.push_back(static_cast<std::uint8_t>((val >> 8U) & 0xFFU));
}

void append_u32_le(std::vector<std::uint8_t> &buf, std::uint32_t val) {
  buf.push_back(static_cast<std::uint8_t>(val & 0xFFU));
  buf.push_back(static_cast<std::uint8_t>((val >> 8U) & 0xFFU));
  buf.push_back(static_cast<std::uint8_t>((val >> 16U) & 0xFFU));
  buf.push_back(static_cast<std::uint8_t>((val >> 24U) & 0xFFU));
}

void append_fourcc(std::vector<std::uint8_t> &buf, const char (&tag)[5]) {
  for (std::size_t i = 0; i < 4U; ++i) {
    buf.push_back(static_cast<std::uint8_t>(tag[i]));
  }
}

void mix_pulse(std::vector<double> &mix, std::uint32_t sample_rate, double start_sec,
               double duration_sec, double freq_hz, double amp, double decay_rate = 0.0) {
  const auto start_idx = static_cast<std::size_t>(std::max(0.0, start_sec * sample_rate));
  const auto count = static_cast<std::size_t>(std::max(0.0, duration_sec * sample_rate));
  const double fade_samples = std::max(1.0, 0.008 * static_cast<double>(sample_rate));

  for (std::size_t i = 0; i < count && (start_idx + i) < mix.size(); ++i) {
    const double t = static_cast<double>(i) / static_cast<double>(sample_rate);
    double env = 1.0;
    if (static_cast<double>(i) < fade_samples) {
      env = static_cast<double>(i) / fade_samples;
    } else if (static_cast<double>(count - 1U - i) < fade_samples) {
      env = static_cast<double>(count - 1U - i) / fade_samples;
    }
    if (decay_rate > 0.0) {
      env *= std::exp(-decay_rate * t);
    }
    mix[start_idx + i] += amp * env * std::sin(kTwoPi * freq_hz * t);
  }
}

} // namespace

std::string_view alert_tone_name(AlertTone tone) noexcept {
  switch (tone) {
  case AlertTone::GentleChime:
    return "М'який дзвіночок";
  case AlertTone::UrgentAlarm:
    return "Спорт-тривога";
  case AlertTone::Chronometer:
  default:
    return "Хронометр";
  }
}

std::vector<std::int16_t> synthesize_pcm16(AlertTone tone, SynthConfig config) {
  const std::uint32_t sr = std::clamp(config.sample_rate, 8'000U, 96'000U);
  const double vol = std::clamp(config.volume, 0.0, 1.0);

  double total_sec = 0.50;
  if (tone == AlertTone::GentleChime) {
    total_sec = 0.85;
  } else if (tone == AlertTone::UrgentAlarm) {
    total_sec = 0.65;
  }

  const auto total_samples = static_cast<std::size_t>(std::llround(total_sec * sr));
  std::vector<double> mix(total_samples, 0.0);

  switch (tone) {
  case AlertTone::Chronometer:
    // Classic crisp dual electronic chronometer beep
    mix_pulse(mix, sr, 0.00, 0.11, 2000.0, 0.70);
    mix_pulse(mix, sr, 0.00, 0.11, 4000.0, 0.18);
    mix_pulse(mix, sr, 0.18, 0.14, 2400.0, 0.75);
    mix_pulse(mix, sr, 0.18, 0.14, 4800.0, 0.18);
    break;
  case AlertTone::GentleChime:
    // Warm rising C-major arpeggio chime with natural decay
    mix_pulse(mix, sr, 0.00, 0.55, 523.25, 0.45, 4.5);
    mix_pulse(mix, sr, 0.12, 0.55, 659.25, 0.45, 4.5);
    mix_pulse(mix, sr, 0.24, 0.60, 783.99, 0.50, 3.8);
    mix_pulse(mix, sr, 0.24, 0.60, 1567.98, 0.15, 6.0);
    break;
  case AlertTone::UrgentAlarm:
    // Triple high-contrast electronic pulse
    mix_pulse(mix, sr, 0.00, 0.12, 1480.0, 0.80);
    mix_pulse(mix, sr, 0.18, 0.12, 1760.0, 0.85);
    mix_pulse(mix, sr, 0.36, 0.20, 2093.0, 0.90);
    break;
  }

  std::vector<std::int16_t> pcm;
  pcm.reserve(total_samples);
  for (const double sample : mix) {
    const double scaled = std::clamp(sample * vol, -1.0, 1.0);
    pcm.push_back(static_cast<std::int16_t>(std::llround(scaled * 32767.0)));
  }
  return pcm;
}

std::vector<std::uint8_t> build_wav_bytes(AlertTone tone, SynthConfig config) {
  const std::uint32_t sr = std::clamp(config.sample_rate, 8'000U, 96'000U);
  const auto pcm = synthesize_pcm16(tone, config);

  const auto data_size = static_cast<std::uint32_t>(pcm.size() * sizeof(std::int16_t));
  const std::uint32_t riff_size = 36U + data_size;
  constexpr std::uint16_t kChannels = 1U;
  constexpr std::uint16_t kBitsPerSample = 16U;
  const std::uint32_t byte_rate = sr * kChannels * (kBitsPerSample / 8U);
  constexpr std::uint16_t kBlockAlign = kChannels * (kBitsPerSample / 8U);

  std::vector<std::uint8_t> wav;
  wav.reserve(44U + data_size);

  append_fourcc(wav, "RIFF");
  append_u32_le(wav, riff_size);
  append_fourcc(wav, "WAVE");

  append_fourcc(wav, "fmt ");
  append_u32_le(wav, 16U); // PCM fmt chunk size
  append_u16_le(wav, 1U);  // AudioFormat = 1 (PCM)
  append_u16_le(wav, kChannels);
  append_u32_le(wav, sr);
  append_u32_le(wav, byte_rate);
  append_u16_le(wav, kBlockAlign);
  append_u16_le(wav, kBitsPerSample);

  append_fourcc(wav, "data");
  append_u32_le(wav, data_size);

  for (const std::int16_t sample : pcm) {
    append_u16_le(wav, static_cast<std::uint16_t>(sample));
  }
  return wav;
}

} // namespace sw::core
