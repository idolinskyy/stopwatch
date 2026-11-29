#pragma once

#include <chrono>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sw::core {

struct UserPreset {
  std::string name{};
  std::chrono::milliseconds duration{0};

  [[nodiscard]] bool operator==(const UserPreset &) const = default;
};

class PresetStore {
public:
  PresetStore() = default;

  // Adds a new preset. Fails if trimmed name is empty, duration <= 0, or name already exists.
  bool add(std::string name, std::chrono::milliseconds duration);

  // Adds or updates a preset by name. Fails if trimmed name is empty or duration <= 0.
  bool upsert(std::string name, std::chrono::milliseconds duration);

  // Removes a preset by exact trimmed name. Returns true if removed.
  bool remove(std::string_view name);

  void clear() noexcept { presets_.clear(); }

  [[nodiscard]] bool empty() const noexcept { return presets_.empty(); }
  [[nodiscard]] std::size_t size() const noexcept { return presets_.size(); }
  [[nodiscard]] const std::vector<UserPreset> &presets() const noexcept { return presets_; }
  [[nodiscard]] std::optional<UserPreset> find(std::string_view name) const;

  [[nodiscard]] std::string serialize() const;
  [[nodiscard]] static PresetStore deserialize(std::string_view data);

private:
  std::vector<UserPreset> presets_{};
};

} // namespace sw::core
