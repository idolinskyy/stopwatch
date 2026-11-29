#include <catch2/catch_test_macros.hpp>
#include <core/sound_synth.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>

namespace {

[[nodiscard]] std::uint16_t read_u16_le(const std::vector<std::uint8_t> &buf, std::size_t off) {
  return static_cast<std::uint16_t>(buf[off] | (static_cast<std::uint16_t>(buf[off + 1U]) << 8U));
}

[[nodiscard]] std::uint32_t read_u32_le(const std::vector<std::uint8_t> &buf, std::size_t off) {
  return static_cast<std::uint32_t>(buf[off]) | (static_cast<std::uint32_t>(buf[off + 1U]) << 8U) |
         (static_cast<std::uint32_t>(buf[off + 2U]) << 16U) |
         (static_cast<std::uint32_t>(buf[off + 3U]) << 24U);
}

[[nodiscard]] std::int32_t peak_abs(const std::vector<std::int16_t> &pcm) {
  std::int32_t peak = 0;
  for (const std::int16_t s : pcm) {
    peak = std::max(peak, std::abs(static_cast<std::int32_t>(s)));
  }
  return peak;
}

} // namespace

TEST_CASE("SoundSynth produces valid RIFF/WAVE headers for all tones", "[core][sound]") {
  for (const auto tone : {sw::core::AlertTone::Chronometer, sw::core::AlertTone::GentleChime,
                          sw::core::AlertTone::UrgentAlarm}) {
    REQUIRE_FALSE(sw::core::alert_tone_name(tone).empty());

    const auto wav = sw::core::build_wav_bytes(tone, {.sample_rate = 22'050U, .volume = 0.8});
    REQUIRE(wav.size() > 44U);

    const std::string_view riff(reinterpret_cast<const char *>(wav.data()), 4U);
    const std::string_view wave(reinterpret_cast<const char *>(wav.data() + 8U), 4U);
    const std::string_view fmt(reinterpret_cast<const char *>(wav.data() + 12U), 4U);
    const std::string_view data(reinterpret_cast<const char *>(wav.data() + 36U), 4U);

    REQUIRE(riff == "RIFF");
    REQUIRE(wave == "WAVE");
    REQUIRE(fmt == "fmt ");
    REQUIRE(data == "data");

    const std::uint32_t data_size = read_u32_le(wav, 40U);
    REQUIRE(data_size == wav.size() - 44U);
    REQUIRE(read_u32_le(wav, 4U) == 36U + data_size);
    REQUIRE(read_u32_le(wav, 16U) == 16U); // PCM fmt size
    REQUIRE(read_u16_le(wav, 20U) == 1U);  // PCM format
    REQUIRE(read_u16_le(wav, 22U) == 1U);  // Mono
    REQUIRE(read_u32_le(wav, 24U) == 22'050U);
    REQUIRE(read_u32_le(wav, 28U) == 44'100U); // Byte rate
    REQUIRE(read_u16_le(wav, 32U) == 2U);      // Block align
    REQUIRE(read_u16_le(wav, 34U) == 16U);     // Bits per sample
  }
}

TEST_CASE("SoundSynth volume scaling, clamping, and tone distinctness", "[core][sound]") {
  const auto silent = sw::core::synthesize_pcm16(sw::core::AlertTone::Chronometer,
                                                 {.sample_rate = 16'000U, .volume = 0.0});
  REQUIRE_FALSE(silent.empty());
  REQUIRE(peak_abs(silent) == 0);

  const auto neg_vol = sw::core::synthesize_pcm16(sw::core::AlertTone::Chronometer,
                                                  {.sample_rate = 16'000U, .volume = -2.0});
  REQUIRE(peak_abs(neg_vol) == 0);

  const auto half_vol = sw::core::synthesize_pcm16(sw::core::AlertTone::Chronometer,
                                                   {.sample_rate = 16'000U, .volume = 0.5});
  const auto full_vol = sw::core::synthesize_pcm16(sw::core::AlertTone::Chronometer,
                                                   {.sample_rate = 16'000U, .volume = 1.0});
  const auto over_vol = sw::core::synthesize_pcm16(sw::core::AlertTone::Chronometer,
                                                   {.sample_rate = 16'000U, .volume = 5.0});

  const std::int32_t half_peak = peak_abs(half_vol);
  const std::int32_t full_peak = peak_abs(full_vol);
  const std::int32_t over_peak = peak_abs(over_vol);

  REQUIRE(full_peak > 15'000);
  REQUIRE(full_peak <= 32'767);
  REQUIRE(over_peak == full_peak);
  REQUIRE(std::abs((half_peak * 2) - full_peak) <= 3);

  // Sample rate clamping check
  const auto clamped_low = sw::core::build_wav_bytes(sw::core::AlertTone::Chronometer,
                                                     {.sample_rate = 100U, .volume = 0.5});
  REQUIRE(read_u32_le(clamped_low, 24U) == 8'000U);

  // Distinct waveforms between tones
  const auto chime = sw::core::synthesize_pcm16(sw::core::AlertTone::GentleChime,
                                                {.sample_rate = 16'000U, .volume = 0.8});
  const auto alarm = sw::core::synthesize_pcm16(sw::core::AlertTone::UrgentAlarm,
                                                {.sample_rate = 16'000U, .volume = 0.8});
  REQUIRE(peak_abs(chime) > 5'000);
  REQUIRE(peak_abs(alarm) > 15'000);
  REQUIRE(chime.size() != alarm.size());
}
