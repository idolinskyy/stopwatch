#pragma once

#include <core/sound_synth.hpp>

#include <QString>

namespace sw::gui {

class SoundPlayer final {
public:
  SoundPlayer();

  void set_tone(sw::core::AlertTone tone);
  [[nodiscard]] sw::core::AlertTone tone() const noexcept { return tone_; }

  void set_volume(double volume);
  [[nodiscard]] double volume() const noexcept { return volume_; }

  void play() const;

private:
  void ensure_cached_wav() const;

  sw::core::AlertTone tone_{sw::core::AlertTone::Chronometer};
  double volume_{0.75};
  QString player_executable_{};
  mutable QString cached_wav_path_{};
  mutable bool dirty_{true};
};

} // namespace sw::gui
