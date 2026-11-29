#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

namespace sw::core {

enum class AlertTone {
  Chronometer = 0,
  GentleChime = 1,
  UrgentAlarm = 2,
};

struct SynthConfig {
  std::uint32_t sample_rate{44'100U};
  double volume{0.75};
};

[[nodiscard]] std::string_view alert_tone_name(AlertTone tone) noexcept;

[[nodiscard]] std::vector<std::int16_t> synthesize_pcm16(AlertTone tone, SynthConfig config = {});

[[nodiscard]] std::vector<std::uint8_t> build_wav_bytes(AlertTone tone, SynthConfig config = {});

} // namespace sw::core
