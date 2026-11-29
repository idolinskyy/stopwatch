#pragma once

#include "digital_board_widget.hpp"

#include <QPoint>
#include <QPushButton>
#include <QSlider>
#include <QWidget>
#include <functional>

namespace sw::gui {

class MiniBoardWindow final : public QWidget {
public:
  static constexpr int kMinOpacityPercent = 35;
  static constexpr int kMaxOpacityPercent = 100;

  explicit MiniBoardWindow(QWidget *parent = nullptr);

  [[nodiscard]] DigitalBoardWidget *board() const noexcept { return board_; }

  void set_callbacks(std::function<void()> on_toggle, std::function<void()> on_secondary,
                     std::function<void()> on_restore);

  void update_controls(bool is_running, bool is_stopwatch);
  void position_in_corner_if_first_show();
  void apply_saved_geometry(const QPoint &pos, const QSize &size);
  [[nodiscard]] bool has_positioned() const noexcept { return positioned_once_; }

  void set_opacity_percent(int percent);
  [[nodiscard]] int opacity_percent() const noexcept { return opacity_percent_; }

  void set_digits_only_mode(bool enabled);
  [[nodiscard]] bool digits_only_mode() const noexcept { return digits_only_mode_; }

  [[nodiscard]] bool controls_visible() const noexcept;

protected:
  void mousePressEvent(QMouseEvent *event) override;
  void mouseMoveEvent(QMouseEvent *event) override;
  void mouseReleaseEvent(QMouseEvent *event) override;
  void mouseDoubleClickEvent(QMouseEvent *event) override;
  void wheelEvent(QWheelEvent *event) override;
  void enterEvent(QEnterEvent *event) override;
  void leaveEvent(QEvent *event) override;

private:
  void update_controls_visibility();

  DigitalBoardWidget *board_{nullptr};
  QWidget *controls_widget_{nullptr};
  QPushButton *toggle_btn_{nullptr};
  QPushButton *secondary_btn_{nullptr};
  QPushButton *digits_only_btn_{nullptr};
  QSlider *opacity_slider_{nullptr};
  QPushButton *restore_btn_{nullptr};

  std::function<void()> on_toggle_{};
  std::function<void()> on_secondary_{};
  std::function<void()> on_restore_{};

  bool dragging_{false};
  bool positioned_once_{false};
  bool hovered_{false};
  bool digits_only_mode_{false};
  int opacity_percent_{95};
  QPoint drag_offset_{};
};

} // namespace sw::gui
