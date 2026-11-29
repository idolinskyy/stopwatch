#include <catch2/catch_test_macros.hpp>
#include <core/user_presets.hpp>

using namespace std::chrono_literals;

TEST_CASE("PresetStore validates inputs, prevents duplicates, and supports upsert/remove",
          "[core][presets]") {
  sw::core::PresetStore store;
  REQUIRE(store.empty());
  REQUIRE(store.size() == 0U);

  // Invalid inputs must be rejected
  REQUIRE_FALSE(store.add("", 10'000ms));
  REQUIRE_FALSE(store.add("   \t\n  ", 10'000ms));
  REQUIRE_FALSE(store.add("Zero", 0ms));
  REQUIRE_FALSE(store.add("Negative", -5'000ms));
  REQUIRE_FALSE(store.upsert("  ", 1'000ms));
  REQUIRE_FALSE(store.upsert("BadDur", 0ms));
  REQUIRE(store.empty());

  // Valid additions with trimming
  REQUIRE(store.add("  Кава  ", 4min));
  REQUIRE(store.add("Медитація", 15min));
  REQUIRE(store.size() == 2U);

  // Duplicate rejection on add (even with surrounding whitespace)
  REQUIRE_FALSE(store.add("Кава", 5min));
  REQUIRE_FALSE(store.add("  Кава ", 5min));
  REQUIRE(store.find("Кава")->duration == 4min);

  // Upsert updates existing in-place and adds new ones
  REQUIRE(store.upsert("Кава", 6min));
  REQUIRE(store.size() == 2U);
  REQUIRE(store.presets()[0].name == "Кава");
  REQUIRE(store.presets()[0].duration == 6min);
  REQUIRE(store.upsert("Розтяжка", 90s));
  REQUIRE(store.size() == 3U);

  // Removal
  REQUIRE_FALSE(store.remove("Неіснуючий"));
  REQUIRE(store.remove("  Медитація  "));
  REQUIRE(store.size() == 2U);
  REQUIRE_FALSE(store.find("Медитація").has_value());
  REQUIRE(store.presets()[0].name == "Кава");
  REQUIRE(store.presets()[1].name == "Розтяжка");
}

TEST_CASE("PresetStore serialization round-trips special characters and handles corrupt payloads",
          "[core][presets]") {
  sw::core::PresetStore original;
  REQUIRE(original.add("☕ Еспресо\t#1", 25'000ms));
  REQUIRE(original.add("Рядок1\nРядок2\\Тест", 1h + 23min + 45s));
  REQUIRE(original.add("Спринт \"Альфа\"", 10min));

  const std::string encoded = original.serialize();
  const auto restored = sw::core::PresetStore::deserialize(encoded);

  REQUIRE(restored.size() == original.size());
  for (std::size_t i = 0; i < original.size(); ++i) {
    REQUIRE(restored.presets()[i] == original.presets()[i]);
  }

  // Corrupt / adversarial lines must be safely ignored without losing valid lines
  const std::string mixed_payload = "\n"
                                    "no_tab_here\n"
                                    "EmptyMs\t\n"
                                    "ZeroMs\t0\n"
                                    "NegMs\t-1000\n"
                                    "NotANum\t12abc\n"
                                    "BadEscape\\q\t5000\n"
                                    "DanglingSlash\\\t5000\n"
                                    "Валідний_1\t45000\r\n"
                                    "Валідний_1\t99999\n" // duplicate must not overwrite first
                                    "Валідний_2\t120000"; // no trailing newline

  const auto parsed = sw::core::PresetStore::deserialize(mixed_payload);
  REQUIRE(parsed.size() == 2U);
  REQUIRE(parsed.presets()[0].name == "Валідний_1");
  REQUIRE(parsed.presets()[0].duration == 45'000ms);
  REQUIRE(parsed.presets()[1].name == "Валідний_2");
  REQUIRE(parsed.presets()[1].duration == 120'000ms);
}
