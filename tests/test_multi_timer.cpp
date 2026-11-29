#include <catch2/catch_test_macros.hpp>
#include <core/multi_timer.hpp>

using namespace std::chrono_literals;

TEST_CASE("MultiTimerManager manages lifecycle, validation, and unique IDs", "[core][multi]") {
  sw::core::MultiTimerManager mgr;
  const auto t0 = sw::core::MultiTimerManager::Clock::now();

  REQUIRE(mgr.empty());
  REQUIRE(mgr.most_urgent(t0) == nullptr);
  REQUIRE_FALSE(mgr.any_active());

  REQUIRE_FALSE(mgr.add_timer("BadZero", 0ms, true, t0).has_value());
  REQUIRE_FALSE(mgr.add_timer("BadNeg", -1s, true, t0).has_value());

  const auto id1 = mgr.add_timer("  Кава  ", 3min, false, t0);
  const auto id2 = mgr.add_timer("   ", 1min, true, t0);
  REQUIRE(id1.has_value());
  REQUIRE(id2.has_value());
  REQUIRE(*id1 != *id2);
  REQUIRE(mgr.size() == 2U);
  REQUIRE(mgr.find(*id1)->name == "Кава");
  REQUIRE(mgr.find(*id2)->name == "Таймер #2");
  REQUIRE(mgr.any_active());

  REQUIRE(mgr.remove_timer(*id1));
  REQUIRE_FALSE(mgr.remove_timer(*id1));
  REQUIRE(mgr.find(*id1) == nullptr);

  // New IDs remain strictly monotonic after deletion
  const auto id3 = mgr.add_timer("Мітинг", 10min, false, t0);
  REQUIRE(id3.has_value());
  REQUIRE(*id3 > *id2);
}

TEST_CASE("MultiTimerManager selects most_urgent accurately and reports simultaneous finishes",
          "[core][multi]") {
  sw::core::MultiTimerManager mgr;
  const auto t0 = sw::core::MultiTimerManager::Clock::now();

  const auto id_long = *mgr.add_timer("Компіляція", 30s, true, t0);
  const auto id_short = *mgr.add_timer("Чай", 10s, true, t0);
  const auto id_mid = *mgr.add_timer("Пауза", 20s, true, t0);

  // Smallest remaining running timer is most urgent
  REQUIRE(mgr.most_urgent(t0 + 2s)->id == id_short);

  // Add +15s to short -> remaining becomes 23s, so id_mid (18s remaining) becomes most urgent!
  REQUIRE(mgr.add_time(id_short, 15s, t0 + 2s));
  REQUIRE(mgr.most_urgent(t0 + 2s)->id == id_mid);

  // Pause id_mid -> id_short (23s) becomes most urgent over id_long (28s)
  REQUIRE(mgr.toggle(id_mid, t0 + 2s));
  REQUIRE(mgr.most_urgent(t0 + 2s)->id == id_short);

  // Add a 5s timer starting at t0+2s AND another 5s timer starting at t0+2s (simultaneous finish)
  const auto id_sim1 = *mgr.add_timer("Сим1", 5s, true, t0 + 2s);
  const auto id_sim2 = *mgr.add_timer("Сим2", 5s, true, t0 + 2s);

  // Advance to t0 + 7s -> both simultaneous timers finish on the same tick!
  const auto finished_now = mgr.update_all(t0 + 7s);
  REQUIRE(finished_now.size() == 2U);
  REQUIRE(finished_now[0] == id_sim1);
  REQUIRE(finished_now[1] == id_sim2);

  // Subsequent tick must NOT re-report already finished timers
  REQUIRE(mgr.update_all(t0 + 8s).empty());

  // Finished timer takes precedence over running timers
  const auto *urgent_after = mgr.most_urgent(t0 + 8s);
  REQUIRE(urgent_after != nullptr);
  REQUIRE(urgent_after->timer.is_finished());

  // If id_long also finishes later at t0 + 30s, id_sim1/id_sim2 have higher overtime than id_long
  const auto finished_later = mgr.update_all(t0 + 30s);
  REQUIRE(finished_later.size() == 2U); // id_short finished at 25s, id_long at 30s
  REQUIRE(finished_later[0] == id_long);
  REQUIRE(finished_later[1] == id_short);
  REQUIRE(mgr.most_urgent(t0 + 31s)->id == id_sim1);
}
