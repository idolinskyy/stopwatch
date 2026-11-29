#include "mini_board_window.hpp"

#include <QApplication>
#include <QEnterEvent>
#include <QHBoxLayout>
#include <QMouseEvent>
#include <QScreen>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

namespace sw::gui {

MiniBoardWindow::MiniBoardWindow(QWidget *parent)
    : QWidget(parent, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint) {
  setWindowTitle(QStringLiteral("StopWatch — Міні-табло"));
  setAttribute(Qt::WA_TranslucentBackground, false);
  setMinimumSize(290, 96);
  setMaximumSize(660, 260);
  resize(380, 146);

  setStyleSheet(QStringLiteral(R"(
    QWidget {
      background-color: #090D12;
      color: #E2E8F0;
      font-family: "Fira Code", "Ubuntu Sans", sans-serif;
    }
    QPushButton {
      background-color: #16202C;
      color: #D8E4F0;
      border: 1px solid #2A3A4E;
      border-radius: 5px;
      padding: 3px 8px;
      font-size: 11px;
      font-weight: bold;
    }
    QPushButton:hover {
      background-color: #223246;
      border-color: #00E5FF;
    }
    QPushButton:checked {
      background-color: #1F6FEB;
      border-color: #58A6FF;
      color: #FFFFFF;
    }
  )"));

  auto *root_layout = new QVBoxLayout(this);
  root_layout->setContentsMargins(6, 6, 6, 6);
  root_layout->setSpacing(4);

  board_ = new DigitalBoardWidget(this);
  board_->set_compact_mode(true);
  board_->setToolTip(QStringLiteral(
    "Перетягування: перемістити | Колесико: розмір | Ctrl+Колесико: прозорість | Подвійний клік: "
    "розгорнути"));
  root_layout->addWidget(board_, 1);

  controls_widget_ = new QWidget(this);
  auto *btn_row = new QHBoxLayout(controls_widget_);
  btn_row->setContentsMargins(2, 0, 2, 0);
  btn_row->setSpacing(5);

  toggle_btn_ = new QPushButton(QStringLiteral("⏸ Пауза"), controls_widget_);
  secondary_btn_ = new QPushButton(QStringLiteral("Коло"), controls_widget_);

  digits_only_btn_ = new QPushButton(QStringLiteral("Min"), controls_widget_);
  digits_only_btn_->setCheckable(true);
  digits_only_btn_->setFixedWidth(36);
  digits_only_btn_->setToolTip(
    QStringLiteral("Режим «тільки цифри»: ховати панель кнопок, коли курсор поза вікном"));

  opacity_slider_ = new QSlider(Qt::Horizontal, controls_widget_);
  opacity_slider_->setRange(kMinOpacityPercent, kMaxOpacityPercent);
  opacity_slider_->setValue(opacity_percent_);
  opacity_slider_->setFixedWidth(64);
  opacity_slider_->setToolTip(QStringLiteral("Прозорість міні-табло (35%..100%)"));

  restore_btn_ = new QPushButton(QStringLiteral("↗"), controls_widget_);
  restore_btn_->setFixedWidth(28);
  restore_btn_->setToolTip(QStringLiteral("Повернути повне вікно програми"));

  btn_row->addWidget(toggle_btn_);
  btn_row->addWidget(secondary_btn_);
  btn_row->addStretch(1);
  btn_row->addWidget(opacity_slider_);
  btn_row->addWidget(digits_only_btn_);
  btn_row->addWidget(restore_btn_);

  root_layout->addWidget(controls_widget_);

  QObject::connect(toggle_btn_, &QPushButton::clicked, this, [this]() {
    if (on_toggle_) {
      on_toggle_();
    }
  });
  QObject::connect(secondary_btn_, &QPushButton::clicked, this, [this]() {
    if (on_secondary_) {
      on_secondary_();
    }
  });
  QObject::connect(restore_btn_, &QPushButton::clicked, this, [this]() {
    if (on_restore_) {
      on_restore_();
    }
  });
  QObject::connect(digits_only_btn_, &QPushButton::toggled, this,
                   [this](bool checked) { set_digits_only_mode(checked); });
  QObject::connect(opacity_slider_, &QSlider::valueChanged, this,
                   [this](int val) { set_opacity_percent(val); });

  set_opacity_percent(opacity_percent_);
}

void MiniBoardWindow::set_callbacks(std::function<void()> on_toggle,
                                    std::function<void()> on_secondary,
                                    std::function<void()> on_restore) {
  on_toggle_ = std::move(on_toggle);
  on_secondary_ = std::move(on_secondary);
  on_restore_ = std::move(on_restore);
}

void MiniBoardWindow::update_controls(bool is_running, bool is_stopwatch) {
  toggle_btn_->setText(is_running ? QStringLiteral("⏸ Пауза") : QStringLiteral("▶ Старт"));
  secondary_btn_->setText(is_stopwatch ? QStringLiteral("Коло") : QStringLiteral("↺ Скинути"));
}

void MiniBoardWindow::position_in_corner_if_first_show() {
  if (positioned_once_) {
    return;
  }
  positioned_once_ = true;
  if (const QScreen *screen = QApplication::primaryScreen(); screen != nullptr) {
    const QRect avail = screen->availableGeometry();
    move(avail.right() - width() - 24, avail.top() + 24);
  }
}

void MiniBoardWindow::apply_saved_geometry(const QPoint &pos, const QSize &size) {
  if (size.isValid()) {
    resize(size.expandedTo(minimumSize()).boundedTo(maximumSize()));
  }
  move(pos);
  positioned_once_ = true;
}

void MiniBoardWindow::set_opacity_percent(int percent) {
  const int clamped = std::clamp(percent, kMinOpacityPercent, kMaxOpacityPercent);
  opacity_percent_ = clamped;
  setWindowOpacity(static_cast<double>(clamped) / 100.0);
  if (opacity_slider_ != nullptr && opacity_slider_->value() != clamped) {
    const QSignalBlocker blocker(opacity_slider_);
    opacity_slider_->setValue(clamped);
  }
}

void MiniBoardWindow::set_digits_only_mode(bool enabled) {
  digits_only_mode_ = enabled;
  if (digits_only_btn_ != nullptr && digits_only_btn_->isChecked() != enabled) {
    const QSignalBlocker blocker(digits_only_btn_);
    digits_only_btn_->setChecked(enabled);
  }
  update_controls_visibility();
}

bool MiniBoardWindow::controls_visible() const noexcept {
  return controls_widget_ != nullptr && !controls_widget_->isHidden();
}

void MiniBoardWindow::update_controls_visibility() {
  if (controls_widget_ == nullptr) {
    return;
  }
  const bool show_controls = !digits_only_mode_ || hovered_;
  controls_widget_->setVisible(show_controls);
}

void MiniBoardWindow::mousePressEvent(QMouseEvent *event) {
  if (event->button() == Qt::LeftButton) {
    dragging_ = true;
    drag_offset_ = event->globalPosition().toPoint() - frameGeometry().topLeft();
    event->accept();
    return;
  }
  QWidget::mousePressEvent(event);
}

void MiniBoardWindow::mouseMoveEvent(QMouseEvent *event) {
  if (dragging_ && (event->buttons() & Qt::LeftButton)) {
    move(event->globalPosition().toPoint() - drag_offset_);
    event->accept();
    return;
  }
  QWidget::mouseMoveEvent(event);
}

void MiniBoardWindow::mouseReleaseEvent(QMouseEvent *event) {
  if (event->button() == Qt::LeftButton) {
    dragging_ = false;
    event->accept();
    return;
  }
  QWidget::mouseReleaseEvent(event);
}

void MiniBoardWindow::mouseDoubleClickEvent(QMouseEvent *event) {
  if (event->button() == Qt::LeftButton && on_restore_) {
    on_restore_();
    event->accept();
    return;
  }
  QWidget::mouseDoubleClickEvent(event);
}

void MiniBoardWindow::wheelEvent(QWheelEvent *event) {
  const int delta_y = event->angleDelta().y();
  if (delta_y == 0) {
    QWidget::wheelEvent(event);
    return;
  }
  const int dir = (delta_y > 0) ? 1 : -1;

  if ((event->modifiers() & Qt::ControlModifier) != 0) {
    set_opacity_percent(opacity_percent_ + dir * 5);
  } else {
    const int new_w = std::clamp(width() + dir * 24, minimumWidth(), maximumWidth());
    const int new_h = std::clamp(static_cast<int>(std::llround(static_cast<double>(new_w) * 0.38)),
                                 minimumHeight(), maximumHeight());
    resize(new_w, new_h);
  }
  event->accept();
}

void MiniBoardWindow::enterEvent(QEnterEvent *event) {
  hovered_ = true;
  update_controls_visibility();
  QWidget::enterEvent(event);
}

void MiniBoardWindow::leaveEvent(QEvent *event) {
  hovered_ = false;
  update_controls_visibility();
  QWidget::leaveEvent(event);
}

} // namespace sw::gui
