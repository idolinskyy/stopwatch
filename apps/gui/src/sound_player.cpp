#include "sound_player.hpp"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <algorithm>
#include <cmath>

namespace sw::gui {

SoundPlayer::SoundPlayer() {
  for (const QString &candidate :
       {QStringLiteral("pw-play"), QStringLiteral("paplay"), QStringLiteral("aplay")}) {
    if (const QString found = QStandardPaths::findExecutable(candidate); !found.isEmpty()) {
      player_executable_ = found;
      break;
    }
  }
}

void SoundPlayer::set_tone(sw::core::AlertTone tone) {
  if (tone_ != tone) {
    tone_ = tone;
    dirty_ = true;
  }
}

void SoundPlayer::set_volume(double volume) {
  const double clamped = std::clamp(volume, 0.0, 1.0);
  if (std::abs(volume_ - clamped) > 0.005) {
    volume_ = clamped;
    dirty_ = true;
  }
}

void SoundPlayer::ensure_cached_wav() const {
  if (!dirty_ && !cached_wav_path_.isEmpty() && QFile::exists(cached_wav_path_)) {
    return;
  }
  const QString dir_path = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
  const QString base_dir = dir_path.isEmpty() ? QDir::tempPath() : dir_path;
  (void)QDir().mkpath(base_dir);

  cached_wav_path_ =
    QDir(base_dir).filePath(QStringLiteral("stopwatch_alert_%1_%2.wav")
                              .arg(static_cast<int>(tone_))
                              .arg(static_cast<int>(std::llround(volume_ * 100.0))));

  const auto bytes = sw::core::build_wav_bytes(
    tone_, sw::core::SynthConfig{.sample_rate = 44'100U, .volume = volume_});
  QFile file(cached_wav_path_);
  if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
    file.write(reinterpret_cast<const char *>(bytes.data()), static_cast<qint64>(bytes.size()));
    file.close();
    dirty_ = false;
  }
}

void SoundPlayer::play() const {
  if (volume_ <= 0.001) {
    return;
  }
  if (!player_executable_.isEmpty()) {
    ensure_cached_wav();
    if (!cached_wav_path_.isEmpty() && QFile::exists(cached_wav_path_)) {
      if (QProcess::startDetached(player_executable_, {cached_wav_path_})) {
        return;
      }
    }
  }
  QApplication::beep();
}

} // namespace sw::gui
