#pragma once

#include "digital_board_widget.hpp"

#include <QPoint>
#include <QPushButton>
#include <QWidget>
#include <functional>

namespace sw::gui {

class MiniBoardWindow final : public QWidget {
public:
  explicit MiniBoardWindow(QWidget *parent = nullptr);

  [[nodiscard]] DigitalBoardWidget *board() const noexcept { return board_; }

  void set_callbacks(std::function<void()> on_toggle, std::function<void()> on_secondary,
                     std::function<void()> on_restore);

  void update_controls(bool is_running, bool is_stopwatch);
  void position_in_corner_if_first_show();

protected:
  void mousePressEvent(QMouseEvent *event) override;
  void mouseMoveEvent(QMouseEvent *event) override;
  void mouseReleaseEvent(QMouseEvent *event) override;
  void mouseDoubleClickEvent(QMouseEvent *event) override;

private:
  DigitalBoardWidget *board_{nullptr};
  QPushButton *toggle_btn_{nullptr};
  QPushButton *secondary_btn_{nullptr};
  QPushButton *restore_btn_{nullptr};

  std::function<void()> on_toggle_{};
  std::function<void()> on_secondary_{};
  std::function<void()> on_restore_{};

  bool dragging_{false};
  bool positioned_once_{false};
  QPoint drag_offset_{};
};

} // namespace sw::gui
