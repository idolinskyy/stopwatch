#pragma once

#include "core/timer.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace sw::core {

struct NamedTimer {
  std::uint64_t id{0U};
  std::string name{};
  CountdownTimer timer{};
};

class MultiTimerManager {
public:
  using Clock = CountdownTimer::Clock;
  using TimePoint = CountdownTimer::TimePoint;

  MultiTimerManager() = default;

  std::optional<std::uint64_t> add_timer(std::string name, std::chrono::milliseconds duration,
                                         bool auto_start = false, TimePoint now = Clock::now());

  bool remove_timer(std::uint64_t id);
  void clear() noexcept { timers_.clear(); }

  [[nodiscard]] NamedTimer *find(std::uint64_t id) noexcept;
  [[nodiscard]] const NamedTimer *find(std::uint64_t id) const noexcept;

  bool toggle(std::uint64_t id, TimePoint now = Clock::now()) noexcept;
  bool reset(std::uint64_t id) noexcept;
  bool add_time(std::uint64_t id, std::chrono::milliseconds delta,
                TimePoint now = Clock::now()) noexcept;

  // Advances all timers and returns IDs of timers that just finished on this tick.
  std::vector<std::uint64_t> update_all(TimePoint now = Clock::now());

  [[nodiscard]] bool any_active() const noexcept;
  [[nodiscard]] const NamedTimer *most_urgent(TimePoint now = Clock::now()) const noexcept;

  [[nodiscard]] bool empty() const noexcept { return timers_.empty(); }
  [[nodiscard]] std::size_t size() const noexcept { return timers_.size(); }
  [[nodiscard]] const std::vector<NamedTimer> &timers() const noexcept { return timers_; }

private:
  std::uint64_t next_id_{1U};
  std::vector<NamedTimer> timers_{};
};

} // namespace sw::core
