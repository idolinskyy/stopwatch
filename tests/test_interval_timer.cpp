#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <core/interval_timer.hpp>

using namespace std::chrono_literals;

TEST_CASE("IntervalTimer built-in programs and validation", "[core][interval]") {
  const auto pomo = sw::core::IntervalTimer::pomodoro_program();
  REQUIRE(pomo.stages.size() == 8U);
  REQUIRE(pomo.stages.back().kind == sw::core::IntervalPhaseKind::LongBreak);

  const auto tabata = sw::core::IntervalTimer::tabata_program();
  REQUIRE(tabata.stages.size() == 16U);

  const auto hiit = sw::core::IntervalTimer::hiit_program();
  REQUIRE(hiit.stages.size() == 12U);

  sw::core::IntervalTimer iv(pomo);
  REQUIRE(iv.total_duration() == 130min);
  REQUIRE(iv.state() == sw::core::IntervalState::Idle);
  REQUIRE(iv.current_stage_index() == 0U);

  // Reject invalid programs without corrupting current program
  sw::core::IntervalProgram empty_prog{.name = "Empty", .stages = {}};
  REQUIRE_FALSE(iv.set_program(empty_prog));
  REQUIRE(iv.stage_count() == 8U);

  sw::core::IntervalProgram zero_stage{
    .name = "Zero",
    .stages = {{.label = "Bad", .duration = 0ms, .kind = sw::core::IntervalPhaseKind::Work}},
  };
  REQUIRE_FALSE(iv.set_program(zero_stage));
  REQUIRE(iv.stage_count() == 8U);
}

TEST_CASE("IntervalTimer transitions stages with exact remainder carry-over and pause/resume",
          "[core][interval]") {
  auto prog = sw::core::IntervalTimer::custom_program("Test", 10s, 5s, 2U, 15s);
  // Stages: [0]: Work 10s, [1]: Break 5s, [2]: Work 10s, [3]: LongBreak 15s (total 40s)
  REQUIRE(prog.stages.size() == 4U);

  sw::core::IntervalTimer iv(std::move(prog));
  REQUIRE(iv.total_duration() == 40s);

  const auto t0 = sw::core::IntervalTimer::Clock::now();
  iv.start(t0);
  REQUIRE(iv.is_running());

  // Halfway through stage 0
  auto res = iv.update(t0 + 5s);
  REQUIRE_FALSE(res.stage_changed);
  REQUIRE_FALSE(res.program_completed);
  REQUIRE(iv.current_stage_index() == 0U);
  REQUIRE(iv.stage_remaining(t0 + 5s) == 5s);
  REQUIRE(iv.stage_progress(t0 + 5s) == Catch::Approx(0.5));
  REQUIRE(iv.total_elapsed(t0 + 5s) == 5s);
  REQUIRE(iv.total_progress(t0 + 5s) == Catch::Approx(0.125));

  // Pause for 100s — elapsed must not advance during pause
  iv.pause(t0 + 5s);
  REQUIRE(iv.state() == sw::core::IntervalState::Paused);
  REQUIRE(iv.stage_remaining(t0 + 105s) == 5s);
  REQUIRE(iv.total_elapsed(t0 + 105s) == 5s);

  // Resume at t0 + 105s and advance 5.25s -> crosses stage 0 with 250ms carried into stage 1!
  iv.start(t0 + 105s);
  res = iv.update(t0 + 105s + 5'250ms);
  REQUIRE(res.stage_changed);
  REQUIRE_FALSE(res.program_completed);
  REQUIRE(iv.current_stage_index() == 1U);
  REQUIRE(iv.stage_elapsed(t0 + 105s + 5'250ms) == 250ms);
  REQUIRE(iv.stage_remaining(t0 + 105s + 5'250ms) == 4'750ms);
  REQUIRE(iv.total_elapsed(t0 + 105s + 5'250ms) == 10'250ms);

  // Large jump: +16s skips remainder of stage 1 (4.75s) AND all of stage 2 (10s),
  // landing 1.25s into stage 3 (15s LongBreak)!
  const auto t_jump = t0 + 105s + 5'250ms + 16s;
  res = iv.update(t_jump);
  REQUIRE(res.stage_changed);
  REQUIRE_FALSE(res.program_completed);
  REQUIRE(iv.current_stage_index() == 3U);
  REQUIRE(iv.stage_elapsed(t_jump) == 1'250ms);
  REQUIRE(iv.stage_remaining(t_jump) == 13'750ms);
  REQUIRE(iv.total_elapsed(t_jump) == 26'250ms);

  // Finish program (+20s > 13.75s remaining)
  res = iv.update(t_jump + 20s);
  REQUIRE(res.stage_changed);
  REQUIRE(res.program_completed);
  REQUIRE(iv.is_completed());
  REQUIRE(iv.stage_remaining(t_jump + 20s) == 0ms);
  REQUIRE(iv.total_elapsed(t_jump + 20s) == 40s);
  REQUIRE(iv.total_progress(t_jump + 20s) == Catch::Approx(1.0));
}

TEST_CASE("IntervalTimer skip_stage and previous_stage handle boundaries cleanly",
          "[core][interval]") {
  sw::core::IntervalTimer iv(sw::core::IntervalTimer::custom_program("Nav", 10s, 5s, 2U, 0ms));
  // 4 stages: 0, 1, 2, 3
  const auto t0 = sw::core::IntervalTimer::Clock::now();

  REQUIRE_FALSE(iv.previous_stage(t0));
  REQUIRE(iv.current_stage_index() == 0U);

  REQUIRE(iv.skip_stage(t0));
  REQUIRE(iv.current_stage_index() == 1U);
  REQUIRE(iv.skip_stage(t0));
  REQUIRE(iv.current_stage_index() == 2U);
  REQUIRE(iv.skip_stage(t0));
  REQUIRE(iv.current_stage_index() == 3U);

  // Skipping last stage completes program
  REQUIRE(iv.skip_stage(t0));
  REQUIRE(iv.is_completed());
  REQUIRE_FALSE(iv.skip_stage(t0));

  // Stepping back from Completed returns to last stage in Paused state
  REQUIRE(iv.previous_stage(t0));
  REQUIRE(iv.state() == sw::core::IntervalState::Paused);
  REQUIRE(iv.current_stage_index() == 3U);
}
