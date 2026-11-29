#pragma once

#include <chrono>
#include <cstddef>
#include <string>
#include <vector>

namespace sw::core {

enum class IntervalPhaseKind {
  Work,
  ShortBreak,
  LongBreak,
  Custom,
};

struct IntervalStage {
  std::string label{};
  std::chrono::milliseconds duration{0};
  IntervalPhaseKind kind{IntervalPhaseKind::Work};
};

struct IntervalProgram {
  std::string name{};
  std::vector<IntervalStage> stages{};
};

enum class IntervalState {
  Idle,
  Running,
  Paused,
  Completed,
};

struct IntervalUpdateResult {
  bool stage_changed{false};
  bool program_completed{false};
};

class IntervalTimer {
public:
  using Clock = std::chrono::steady_clock;
  using TimePoint = Clock::time_point;

  IntervalTimer();
  explicit IntervalTimer(IntervalProgram program);

  bool set_program(IntervalProgram program);
  [[nodiscard]] const IntervalProgram &program() const noexcept { return program_; }

  void start(TimePoint now = Clock::now()) noexcept;
  void pause(TimePoint now = Clock::now()) noexcept;
  void toggle(TimePoint now = Clock::now()) noexcept;
  void reset() noexcept;

  bool skip_stage(TimePoint now = Clock::now()) noexcept;
  bool previous_stage(TimePoint now = Clock::now()) noexcept;

  IntervalUpdateResult update(TimePoint now = Clock::now()) noexcept;

  [[nodiscard]] IntervalState state() const noexcept { return state_; }
  [[nodiscard]] bool is_running() const noexcept { return state_ == IntervalState::Running; }
  [[nodiscard]] bool is_completed() const noexcept { return state_ == IntervalState::Completed; }

  [[nodiscard]] std::size_t current_stage_index() const noexcept { return current_index_; }
  [[nodiscard]] std::size_t stage_count() const noexcept { return program_.stages.size(); }
  [[nodiscard]] const IntervalStage *current_stage() const noexcept;

  [[nodiscard]] std::chrono::milliseconds
  stage_remaining(TimePoint now = Clock::now()) const noexcept;
  [[nodiscard]] std::chrono::milliseconds
  stage_elapsed(TimePoint now = Clock::now()) const noexcept;
  [[nodiscard]] double stage_progress(TimePoint now = Clock::now()) const noexcept;

  [[nodiscard]] std::chrono::milliseconds total_duration() const noexcept;
  [[nodiscard]] std::chrono::milliseconds
  total_elapsed(TimePoint now = Clock::now()) const noexcept;
  [[nodiscard]] double total_progress(TimePoint now = Clock::now()) const noexcept;

  [[nodiscard]] static IntervalProgram pomodoro_program();
  [[nodiscard]] static IntervalProgram tabata_program();
  [[nodiscard]] static IntervalProgram hiit_program();
  [[nodiscard]] static IntervalProgram
  custom_program(std::string name, std::chrono::milliseconds work_duration,
                 std::chrono::milliseconds rest_duration, std::size_t rounds,
                 std::chrono::milliseconds long_break = std::chrono::milliseconds{0});

private:
  [[nodiscard]] std::chrono::nanoseconds raw_stage_elapsed_ns(TimePoint now) const noexcept;

  IntervalProgram program_{};
  IntervalState state_{IntervalState::Idle};
  std::size_t current_index_{0U};
  TimePoint stage_start_time_{};
  std::chrono::nanoseconds stage_accumulated_ns_{0};
};

} // namespace sw::core
