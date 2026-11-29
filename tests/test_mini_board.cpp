#include <catch2/catch_approx.hpp>
#include <catch2/catch_session.hpp>
#include <catch2/catch_test_macros.hpp>

#include "mini_board_window.hpp"

#include <QApplication>
#include <QCoreApplication>
#include <QEnterEvent>
#include <QWheelEvent>

TEST_CASE("MiniBoardWindow enforces opacity bounds and wheel adjustments", "[gui][mini]") {
  sw::gui::MiniBoardWindow win;

  win.set_opacity_percent(0);
  REQUIRE(win.opacity_percent() == sw::gui::MiniBoardWindow::kMinOpacityPercent);
  REQUIRE(win.windowOpacity() ==
          Catch::Approx(static_cast<double>(sw::gui::MiniBoardWindow::kMinOpacityPercent) / 100.0)
            .margin(0.01));

  win.set_opacity_percent(250);
  REQUIRE(win.opacity_percent() == sw::gui::MiniBoardWindow::kMaxOpacityPercent);
  REQUIRE(win.windowOpacity() == Catch::Approx(1.0).margin(0.01));

  win.set_opacity_percent(70);
  REQUIRE(win.opacity_percent() == 70);
  REQUIRE(win.windowOpacity() == Catch::Approx(0.70).margin(0.01));

  // Ctrl + Wheel down reduces opacity by 5%
  QWheelEvent ctrl_down(QPointF(10, 10), QPointF(10, 10), QPoint(0, 0), QPoint(0, -120),
                        Qt::NoButton, Qt::ControlModifier, Qt::NoScrollPhase, false);
  QCoreApplication::sendEvent(&win, &ctrl_down);
  REQUIRE(win.opacity_percent() == 65);

  // Wheel up (no Ctrl) grows the window within bounds
  const int w_before = win.width();
  QWheelEvent grow(QPointF(10, 10), QPointF(10, 10), QPoint(0, 0), QPoint(0, 120), Qt::NoButton,
                   Qt::NoModifier, Qt::NoScrollPhase, false);
  QCoreApplication::sendEvent(&win, &grow);
  REQUIRE(win.width() > w_before);
  REQUIRE(win.width() <= win.maximumWidth());
}

TEST_CASE("MiniBoardWindow digits-only mode auto-hides and reveals controls on hover",
          "[gui][mini]") {
  sw::gui::MiniBoardWindow win;
  REQUIRE_FALSE(win.digits_only_mode());
  REQUIRE(win.controls_visible());

  // Enable digits-only mode -> controls hide while not hovered
  win.set_digits_only_mode(true);
  REQUIRE(win.digits_only_mode());
  REQUIRE_FALSE(win.controls_visible());

  // Hover enter -> controls appear
  QEnterEvent enter_ev(QPointF(20, 20), QPointF(20, 20), QPointF(20, 20));
  QCoreApplication::sendEvent(&win, &enter_ev);
  REQUIRE(win.controls_visible());

  // Hover leave -> controls hide again
  QEvent leave_ev(QEvent::Leave);
  QCoreApplication::sendEvent(&win, &leave_ev);
  REQUIRE_FALSE(win.controls_visible());

  // Disabling digits-only mode restores persistent controls
  win.set_digits_only_mode(false);
  REQUIRE(win.controls_visible());
}

TEST_CASE("MiniBoardWindow saved geometry respects min/max constraints", "[gui][mini]") {
  sw::gui::MiniBoardWindow win;
  REQUIRE_FALSE(win.has_positioned());

  win.apply_saved_geometry(QPoint(120, 80), QSize(50, 20));
  REQUIRE(win.has_positioned());
  REQUIRE(win.width() >= win.minimumWidth());
  REQUIRE(win.height() >= win.minimumHeight());

  win.apply_saved_geometry(QPoint(200, 100), QSize(5000, 5000));
  REQUIRE(win.width() <= win.maximumWidth());
  REQUIRE(win.height() <= win.maximumHeight());
}

int main(int argc, char *argv[]) {
  qputenv("QT_QPA_PLATFORM", QByteArrayLiteral("offscreen"));
  QApplication app(argc, argv);
  return Catch::Session().run(argc, argv);
}
