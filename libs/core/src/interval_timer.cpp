#include "core/interval_timer.hpp"

#include <algorithm>
#include <format>
#include <utility>

namespace sw::core {

IntervalTimer::IntervalTimer() : program_(pomodoro_program()) {}

IntervalTimer::IntervalTimer(IntervalProgram program) {
  if (!set_program(std::move(program))) {
    program_ = pomodoro_program();
  }
}

bool IntervalTimer::set_program(IntervalProgram program) {
  if (program.stages.empty()) {
    return false;
  }
  for (const auto &stage : program.stages) {
    if (stage.duration.count() <= 0) {
      return false;
    }
  }
  program_ = std::move(program);
  reset();
  return true;
}

void IntervalTimer::start(TimePoint now) noexcept {
  if (program_.stages.empty() || state_ == IntervalState::Running) {
    return;
  }
  if (state_ == IntervalState::Completed) {
    reset();
  }
  stage_start_time_ = now;
  state_ = IntervalState::Running;
}

void IntervalTimer::pause(TimePoint now) noexcept {
  if (state_ != IntervalState::Running) {
    return;
  }
  if (now > stage_start_time_) {
    stage_accumulated_ns_ += (now - stage_start_time_);
  }
  state_ = IntervalState::Paused;
}

void IntervalTimer::toggle(TimePoint now) noexcept {
  if (state_ == IntervalState::Running) {
    pause(now);
  } else {
    start(now);
  }
}

void IntervalTimer::reset() noexcept {
  state_ = IntervalState::Idle;
  current_index_ = 0U;
  stage_start_time_ = TimePoint{};
  stage_accumulated_ns_ = std::chrono::nanoseconds{0};
}

bool IntervalTimer::skip_stage(TimePoint now) noexcept {
  if (program_.stages.empty() || state_ == IntervalState::Completed) {
    return false;
  }
  stage_accumulated_ns_ = std::chrono::nanoseconds{0};
  stage_start_time_ = now;

  if (current_index_ + 1U >= program_.stages.size()) {
    state_ = IntervalState::Completed;
    return true;
  }
  ++current_index_;
  return true;
}

bool IntervalTimer::previous_stage(TimePoint now) noexcept {
  if (program_.stages.empty()) {
    return false;
  }
  stage_accumulated_ns_ = std::chrono::nanoseconds{0};
  stage_start_time_ = now;

  if (state_ == IntervalState::Completed) {
    current_index_ = program_.stages.size() - 1U;
    state_ = IntervalState::Paused;
    return true;
  }
  if (current_index_ == 0U) {
    return false;
  }
  --current_index_;
  return true;
}

IntervalUpdateResult IntervalTimer::update(TimePoint now) noexcept {
  IntervalUpdateResult result{};
  if (state_ != IntervalState::Running || program_.stages.empty()) {
    return result;
  }

  auto elapsed_ns = raw_stage_elapsed_ns(now);
  while (current_index_ < program_.stages.size()) {
    const auto stage_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
      program_.stages[current_index_].duration);
    if (elapsed_ns < stage_ns) {
      break;
    }

    elapsed_ns -= stage_ns;
    result.stage_changed = true;

    if (current_index_ + 1U >= program_.stages.size()) {
      stage_accumulated_ns_ = stage_ns;
      stage_start_time_ = now;
      state_ = IntervalState::Completed;
      result.program_completed = true;
      return result;
    }

    ++current_index_;
  }

  if (result.stage_changed) {
    stage_accumulated_ns_ = elapsed_ns;
    stage_start_time_ = now;
  }
  return result;
}

const IntervalStage *IntervalTimer::current_stage() const noexcept {
  if (program_.stages.empty() || current_index_ >= program_.stages.size()) {
    return nullptr;
  }
  return &program_.stages[current_index_];
}

std::chrono::nanoseconds IntervalTimer::raw_stage_elapsed_ns(TimePoint now) const noexcept {
  if (state_ == IntervalState::Running && now > stage_start_time_) {
    return stage_accumulated_ns_ + (now - stage_start_time_);
  }
  return stage_accumulated_ns_;
}

std::chrono::milliseconds IntervalTimer::stage_elapsed(TimePoint now) const noexcept {
  const auto *stage = current_stage();
  if (stage == nullptr) {
    return std::chrono::milliseconds{0};
  }
  if (state_ == IntervalState::Completed) {
    return stage->duration;
  }
  const auto stage_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(stage->duration);
  const auto clamped = std::min(raw_stage_elapsed_ns(now), stage_ns);
  return std::chrono::duration_cast<std::chrono::milliseconds>(clamped);
}

std::chrono::milliseconds IntervalTimer::stage_remaining(TimePoint now) const noexcept {
  const auto *stage = current_stage();
  if (stage == nullptr || state_ == IntervalState::Completed) {
    return std::chrono::milliseconds{0};
  }
  const auto stage_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(stage->duration);
  const auto elapsed_ns = raw_stage_elapsed_ns(now);
  if (elapsed_ns >= stage_ns) {
    return std::chrono::milliseconds{0};
  }
  return std::chrono::duration_cast<std::chrono::milliseconds>(stage_ns - elapsed_ns);
}

double IntervalTimer::stage_progress(TimePoint now) const noexcept {
  const auto *stage = current_stage();
  if (stage == nullptr || stage->duration.count() <= 0) {
    return 0.0;
  }
  if (state_ == IntervalState::Completed) {
    return 1.0;
  }
  const auto stage_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(stage->duration);
  const double ratio =
    static_cast<double>(raw_stage_elapsed_ns(now).count()) / static_cast<double>(stage_ns.count());
  return std::clamp(ratio, 0.0, 1.0);
}

std::chrono::milliseconds IntervalTimer::total_duration() const noexcept {
  std::int64_t sum_ms = 0;
  for (const auto &stage : program_.stages) {
    sum_ms += stage.duration.count();
  }
  return std::chrono::milliseconds{sum_ms};
}

std::chrono::milliseconds IntervalTimer::total_elapsed(TimePoint now) const noexcept {
  if (program_.stages.empty()) {
    return std::chrono::milliseconds{0};
  }
  if (state_ == IntervalState::Completed) {
    return total_duration();
  }
  std::int64_t sum_ms = 0;
  for (std::size_t i = 0; i < current_index_ && i < program_.stages.size(); ++i) {
    sum_ms += program_.stages[i].duration.count();
  }
  sum_ms += stage_elapsed(now).count();
  return std::chrono::milliseconds{sum_ms};
}

double IntervalTimer::total_progress(TimePoint now) const noexcept {
  const auto total_ms = total_duration().count();
  if (total_ms <= 0) {
    return 0.0;
  }
  const double ratio =
    static_cast<double>(total_elapsed(now).count()) / static_cast<double>(total_ms);
  return std::clamp(ratio, 0.0, 1.0);
}

IntervalProgram IntervalTimer::pomodoro_program() {
  return custom_program("Помодоро 25/5/15 ×4", std::chrono::minutes{25}, std::chrono::minutes{5},
                        4U, std::chrono::minutes{15});
}

IntervalProgram IntervalTimer::tabata_program() {
  return custom_program("Табата 20с/10с ×8", std::chrono::seconds{20}, std::chrono::seconds{10}, 8U,
                        std::chrono::milliseconds{0});
}

IntervalProgram IntervalTimer::hiit_program() {
  return custom_program("HIIT 45с/15с ×6", std::chrono::seconds{45}, std::chrono::seconds{15}, 6U,
                        std::chrono::milliseconds{0});
}

IntervalProgram IntervalTimer::custom_program(std::string name,
                                              std::chrono::milliseconds work_duration,
                                              std::chrono::milliseconds rest_duration,
                                              std::size_t rounds,
                                              std::chrono::milliseconds long_break) {
  IntervalProgram prog{.name = std::move(name), .stages = {}};
  if (work_duration.count() <= 0 || rounds == 0U) {
    return prog;
  }

  for (std::size_t r = 1U; r <= rounds; ++r) {
    prog.stages.push_back(IntervalStage{
      .label = std::format("Фокус #{}/{}", r, rounds),
      .duration = work_duration,
      .kind = IntervalPhaseKind::Work,
    });

    if (r < rounds) {
      if (rest_duration.count() > 0) {
        prog.stages.push_back(IntervalStage{
          .label = std::format("Перерва #{}", r),
          .duration = rest_duration,
          .kind = IntervalPhaseKind::ShortBreak,
        });
      }
    } else if (long_break.count() > 0) {
      prog.stages.push_back(IntervalStage{
        .label = "Довга перерва",
        .duration = long_break,
        .kind = IntervalPhaseKind::LongBreak,
      });
    } else if (rest_duration.count() > 0) {
      prog.stages.push_back(IntervalStage{
        .label = std::format("Відпочинок #{}", r),
        .duration = rest_duration,
        .kind = IntervalPhaseKind::ShortBreak,
      });
    }
  }
  return prog;
}

} // namespace sw::core
