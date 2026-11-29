#include "core/user_presets.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdint>
#include <format>

namespace sw::core {

namespace {

[[nodiscard]] std::string trim_copy(std::string_view sv) {
  while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front())) != 0) {
    sv.remove_prefix(1);
  }
  while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back())) != 0) {
    sv.remove_suffix(1);
  }
  return std::string{sv};
}

[[nodiscard]] std::string escape_field(std::string_view sv) {
  std::string out;
  out.reserve(sv.size());
  for (const char ch : sv) {
    switch (ch) {
    case '\\':
      out += "\\\\";
      break;
    case '\t':
      out += "\\t";
      break;
    case '\n':
      out += "\\n";
      break;
    case '\r':
      out += "\\r";
      break;
    default:
      out.push_back(ch);
      break;
    }
  }
  return out;
}

[[nodiscard]] std::optional<std::string> unescape_field(std::string_view sv) {
  std::string out;
  out.reserve(sv.size());
  for (std::size_t i = 0; i < sv.size(); ++i) {
    if (sv[i] == '\\') {
      if (i + 1U >= sv.size()) {
        return std::nullopt;
      }
      ++i;
      switch (sv[i]) {
      case '\\':
        out.push_back('\\');
        break;
      case 't':
        out.push_back('\t');
        break;
      case 'n':
        out.push_back('\n');
        break;
      case 'r':
        out.push_back('\r');
        break;
      default:
        return std::nullopt;
      }
    } else {
      out.push_back(sv[i]);
    }
  }
  return out;
}

} // namespace

bool PresetStore::add(std::string name, std::chrono::milliseconds duration) {
  std::string clean_name = trim_copy(name);
  if (clean_name.empty() || duration.count() <= 0) {
    return false;
  }
  const auto it =
    std::ranges::find_if(presets_, [&](const UserPreset &item) { return item.name == clean_name; });
  if (it != presets_.end()) {
    return false;
  }
  presets_.push_back(UserPreset{.name = std::move(clean_name), .duration = duration});
  return true;
}

bool PresetStore::upsert(std::string name, std::chrono::milliseconds duration) {
  std::string clean_name = trim_copy(name);
  if (clean_name.empty() || duration.count() <= 0) {
    return false;
  }
  const auto it =
    std::ranges::find_if(presets_, [&](const UserPreset &item) { return item.name == clean_name; });
  if (it != presets_.end()) {
    it->duration = duration;
    return true;
  }
  presets_.push_back(UserPreset{.name = std::move(clean_name), .duration = duration});
  return true;
}

bool PresetStore::remove(std::string_view name) {
  const std::string clean_name = trim_copy(name);
  const auto it =
    std::ranges::find_if(presets_, [&](const UserPreset &item) { return item.name == clean_name; });
  if (it == presets_.end()) {
    return false;
  }
  presets_.erase(it);
  return true;
}

std::optional<UserPreset> PresetStore::find(std::string_view name) const {
  const std::string clean_name = trim_copy(name);
  const auto it =
    std::ranges::find_if(presets_, [&](const UserPreset &item) { return item.name == clean_name; });
  if (it == presets_.end()) {
    return std::nullopt;
  }
  return *it;
}

std::string PresetStore::serialize() const {
  std::string out;
  for (const auto &preset : presets_) {
    out += std::format("{}\t{}\n", escape_field(preset.name), preset.duration.count());
  }
  return out;
}

PresetStore PresetStore::deserialize(std::string_view data) {
  PresetStore store;
  std::size_t pos = 0;
  while (pos < data.size()) {
    const auto nl = data.find('\n', pos);
    std::string_view line =
      (nl == std::string_view::npos) ? data.substr(pos) : data.substr(pos, nl - pos);
    pos = (nl == std::string_view::npos) ? data.size() : (nl + 1U);

    if (!line.empty() && line.back() == '\r') {
      line.remove_suffix(1);
    }
    if (line.empty()) {
      continue;
    }

    const auto tab = line.find('\t');
    if (tab == std::string_view::npos) {
      continue;
    }

    const std::string_view raw_name = line.substr(0, tab);
    const std::string_view raw_ms = line.substr(tab + 1U);
    if (raw_ms.empty()) {
      continue;
    }

    const auto decoded_name = unescape_field(raw_name);
    if (!decoded_name.has_value()) {
      continue;
    }

    std::int64_t ms_val = 0;
    const auto *first = raw_ms.data();
    const auto *last = raw_ms.data() + raw_ms.size();
    const auto [ptr, ec] = std::from_chars(first, last, ms_val);
    if (ec != std::errc{} || ptr != last || ms_val <= 0) {
      continue;
    }

    (void)store.add(*decoded_name, std::chrono::milliseconds{ms_val});
  }
  return store;
}

} // namespace sw::core
