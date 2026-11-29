#include "core/multi_timer.hpp"

#include <algorithm>
#include <cctype>
#include <format>
#include <string_view>

namespace sw::core {

namespace {

[[nodiscard]] std::string trim_name(std::string_view sv) {
  while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front())) != 0) {
    sv.remove_prefix(1);
  }
  while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back())) != 0) {
    sv.remove_suffix(1);
  }
  return std::string{sv};
}

} // namespace

std::optional<std::uint64_t> MultiTimerManager::add_timer(std::string name,
                                                          std::chrono::milliseconds duration,
                                                          bool auto_start, TimePoint now) {
  if (duration.count() <= 0) {
    return std::nullopt;
  }

  const std::uint64_t id = next_id_++;
  std::string clean_name = trim_name(name);
  if (clean_name.empty()) {
    clean_name = std::format("Таймер #{}", id);
  }

  NamedTimer item{
    .id = id,
    .name = std::move(clean_name),
    .timer = CountdownTimer(duration),
  };
  if (auto_start) {
    item.timer.start(now);
  }
  timers_.push_back(std::move(item));
  return id;
}

bool MultiTimerManager::remove_timer(std::uint64_t id) {
  const auto it =
    std::ranges::find_if(timers_, [id](const NamedTimer &item) { return item.id == id; });
  if (it == timers_.end()) {
    return false;
  }
  timers_.erase(it);
  return true;
}

NamedTimer *MultiTimerManager::find(std::uint64_t id) noexcept {
  const auto it =
    std::ranges::find_if(timers_, [id](const NamedTimer &item) { return item.id == id; });
  return (it == timers_.end()) ? nullptr : &(*it);
}

const NamedTimer *MultiTimerManager::find(std::uint64_t id) const noexcept {
  const auto it =
    std::ranges::find_if(timers_, [id](const NamedTimer &item) { return item.id == id; });
  return (it == timers_.end()) ? nullptr : &(*it);
}

bool MultiTimerManager::toggle(std::uint64_t id, TimePoint now) noexcept {
  if (auto *item = find(id); item != nullptr) {
    item->timer.toggle(now);
    return true;
  }
  return false;
}

bool MultiTimerManager::reset(std::uint64_t id) noexcept {
  if (auto *item = find(id); item != nullptr) {
    item->timer.reset();
    return true;
  }
  return false;
}

bool MultiTimerManager::add_time(std::uint64_t id, std::chrono::milliseconds delta,
                                 TimePoint now) noexcept {
  if (auto *item = find(id); item != nullptr) {
    item->timer.add_time(delta, now);
    return true;
  }
  return false;
}

std::vector<std::uint64_t> MultiTimerManager::update_all(TimePoint now) {
  std::vector<std::uint64_t> finished_ids;
  for (auto &item : timers_) {
    if (item.timer.update(now)) {
      finished_ids.push_back(item.id);
    }
  }
  return finished_ids;
}

bool MultiTimerManager::any_active() const noexcept {
  return std::ranges::any_of(timers_, [](const NamedTimer &item) {
    return item.timer.is_running() || item.timer.is_finished();
  });
}

const NamedTimer *MultiTimerManager::most_urgent(TimePoint now) const noexcept {
  if (timers_.empty()) {
    return nullptr;
  }

  // Priority 1: Finished timers (highest overtime first)
  const NamedTimer *best_finished = nullptr;
  for (const auto &item : timers_) {
    if (item.timer.is_finished()) {
      if (best_finished == nullptr ||
          item.timer.overtime(now) > best_finished->timer.overtime(now)) {
        best_finished = &item;
      }
    }
  }
  if (best_finished != nullptr) {
    return best_finished;
  }

  // Priority 2: Running timers (smallest remaining time first)
  const NamedTimer *best_running = nullptr;
  for (const auto &item : timers_) {
    if (item.timer.is_running()) {
      if (best_running == nullptr ||
          item.timer.remaining(now) < best_running->timer.remaining(now)) {
        best_running = &item;
      }
    }
  }
  if (best_running != nullptr) {
    return best_running;
  }

  // Priority 3: First available timer (Paused or Idle)
  return &timers_.front();
}

} // namespace sw::core
