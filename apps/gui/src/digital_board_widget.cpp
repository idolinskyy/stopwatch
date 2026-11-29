#include "digital_board_widget.hpp"

#include <QFont>
#include <QFontMetricsF>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPolygonF>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace sw::gui {

namespace {

// Bitmask for 7 segments: A=1<<0, B=1<<1, C=1<<2, D=1<<3, E=1<<4, F=1<<5, G=1<<6
[[nodiscard]] std::uint8_t segment_mask_for(char ch) noexcept {
  switch (ch) {
  case '0':
    return 0b0111111;
  case '1':
    return 0b0000110;
  case '2':
    return 0b1011011;
  case '3':
    return 0b1001111;
  case '4':
    return 0b1100110;
  case '5':
    return 0b1101101;
  case '6':
    return 0b1111101;
  case '7':
    return 0b0000111;
  case '8':
    return 0b1111111;
  case '9':
    return 0b1101111;
  case '-':
    return 0b1000000;
  default:
    return 0;
  }
}

[[nodiscard]] QPointF slant_pt(double x, double y, double cx, double cy) noexcept {
  constexpr double kSlant = -0.095; // ~5.5 deg italic slant
  return QPointF(x + (y - cy) * kSlant, y + (cx * 0.0));
}

} // namespace

DigitalBoardWidget::DigitalBoardWidget(QWidget *parent) : QWidget(parent) {
  setMinimumSize(minimumSizeHint());
  setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
}

void DigitalBoardWidget::set_compact_mode(bool compact) {
  if (compact_mode_ != compact) {
    compact_mode_ = compact;
    setMinimumSize(minimumSizeHint());
    updateGeometry();
    update();
  }
}

void DigitalBoardWidget::set_mode_title(const QString &title) {
  if (mode_title_ != title) {
    mode_title_ = title;
    update();
  }
}

void DigitalBoardWidget::set_status_text(const QString &status, bool active, bool alert) {
  if (status_text_ != status || is_active_ != active || is_alert_ != alert) {
    status_text_ = status;
    is_active_ = active;
    is_alert_ = alert;
    update();
  }
}

void DigitalBoardWidget::set_main_time(const QString &hh_mm_ss, const QString &millis_part,
                                       const QString &prefix_sign) {
  if (main_text_ != hh_mm_ss || millis_text_ != millis_part || prefix_sign_ != prefix_sign) {
    main_text_ = hh_mm_ss;
    millis_text_ = millis_part;
    prefix_sign_ = prefix_sign;
    update();
  }
}

void DigitalBoardWidget::set_sub_left(const QString &text) {
  if (sub_left_ != text) {
    sub_left_ = text;
    update();
  }
}

void DigitalBoardWidget::set_sub_right(const QString &text) {
  if (sub_right_ != text) {
    sub_right_ = text;
    update();
  }
}

void DigitalBoardWidget::set_progress(double ratio, bool show_bar) {
  const double clamped = std::clamp(ratio, 0.0, 1.0);
  if (std::abs(progress_ - clamped) > 0.0005 || show_progress_ != show_bar) {
    progress_ = clamped;
    show_progress_ = show_bar;
    update();
  }
}

void DigitalBoardWidget::set_theme(BoardTheme theme) {
  if (theme_ != theme) {
    theme_ = theme;
    update();
  }
}

void DigitalBoardWidget::set_font_style(BoardFontStyle style) {
  if (font_style_ != style) {
    font_style_ = style;
    update();
  }
}

void DigitalBoardWidget::set_electro_font_family(const QString &family) {
  if (!family.isEmpty() && electro_family_ != family) {
    electro_family_ = family;
    update();
  }
}

QSize DigitalBoardWidget::minimumSizeHint() const {
  if (compact_mode_) {
    return QSize(280, 88);
  }
  return QSize(540, 195);
}

QSize DigitalBoardWidget::sizeHint() const {
  if (compact_mode_) {
    return QSize(340, 102);
  }
  return QSize(680, 215);
}

DigitalBoardWidget::PaletteColors DigitalBoardWidget::current_palette() const noexcept {
  if (is_alert_) {
    return PaletteColors{
      .bg_top = QColor(28, 7, 11),
      .bg_bottom = QColor(16, 4, 7),
      .bezel_border = QColor(255, 60, 90, 210),
      .primary = QColor(255, 65, 95),
      .glow = QColor(255, 35, 75, 95),
      .ghost = QColor(255, 65, 95, 22),
      .sub_text = QColor(255, 165, 180),
    };
  }

  switch (theme_) {
  case BoardTheme::Amber:
    return PaletteColors{
      .bg_top = QColor(20, 15, 7),
      .bg_bottom = QColor(11, 8, 4),
      .bezel_border = QColor(245, 166, 35, 120),
      .primary = QColor(255, 180, 0),
      .glow = QColor(255, 165, 0, 80),
      .ghost = QColor(255, 180, 0, 20),
      .sub_text = QColor(235, 195, 120),
    };
  case BoardTheme::Cyan:
    return PaletteColors{
      .bg_top = QColor(7, 17, 24),
      .bg_bottom = QColor(4, 10, 15),
      .bezel_border = QColor(0, 225, 255, 120),
      .primary = QColor(0, 232, 255),
      .glow = QColor(0, 210, 255, 80),
      .ghost = QColor(0, 232, 255, 20),
      .sub_text = QColor(145, 225, 245),
    };
  case BoardTheme::Crimson:
    return PaletteColors{
      .bg_top = QColor(22, 8, 12),
      .bg_bottom = QColor(12, 4, 7),
      .bezel_border = QColor(255, 55, 95, 130),
      .primary = QColor(255, 60, 100),
      .glow = QColor(255, 45, 85, 85),
      .ghost = QColor(255, 60, 100, 22),
      .sub_text = QColor(245, 155, 175),
    };
  case BoardTheme::Emerald:
  default:
    return PaletteColors{
      .bg_top = QColor(7, 19, 14),
      .bg_bottom = QColor(4, 11, 8),
      .bezel_border = QColor(0, 255, 136, 120),
      .primary = QColor(0, 255, 136),
      .glow = QColor(0, 255, 136, 80),
      .ghost = QColor(0, 255, 136, 20),
      .sub_text = QColor(140, 235, 185),
    };
  }
}

void DigitalBoardWidget::draw_seven_segment_char(QPainter &painter, QRectF rect, char ch,
                                                 const QColor &lit_color, const QColor &ghost_color,
                                                 const QColor &glow_color) {
  const double w = rect.width();
  const double h = rect.height();
  const double cx = rect.center().x();
  const double cy = rect.center().y();

  if (ch == ':') {
    const double dot_r = std::max(2.2, w * 0.22);
    const QPointF p1 = slant_pt(cx, rect.top() + h * 0.33, cx, cy);
    const QPointF p2 = slant_pt(cx, rect.top() + h * 0.67, cx, cy);
    painter.setPen(Qt::NoPen);
    painter.setBrush(glow_color);
    painter.drawEllipse(p1, dot_r * 1.6, dot_r * 1.6);
    painter.drawEllipse(p2, dot_r * 1.6, dot_r * 1.6);
    painter.setBrush(lit_color);
    painter.drawEllipse(p1, dot_r, dot_r);
    painter.drawEllipse(p2, dot_r, dot_r);
    return;
  }

  if (ch == '.') {
    const double dot_r = std::max(2.2, w * 0.24);
    const QPointF p = slant_pt(cx, rect.bottom() - dot_r * 1.3, cx, cy);
    painter.setPen(Qt::NoPen);
    painter.setBrush(glow_color);
    painter.drawEllipse(p, dot_r * 1.6, dot_r * 1.6);
    painter.setBrush(lit_color);
    painter.drawEllipse(p, dot_r, dot_r);
    return;
  }

  if (ch == '+') {
    const double bar_t = std::max(2.4, w * 0.16);
    const double arm = std::min(w, h) * 0.32;
    painter.setPen(QPen(lit_color, bar_t, Qt::SolidLine, Qt::RoundCap));
    painter.drawLine(QPointF(cx - arm, cy), QPointF(cx + arm, cy));
    painter.drawLine(QPointF(cx, cy - arm), QPointF(cx, cy + arm));
    return;
  }

  const double t = std::clamp(w * 0.165, 2.5, 13.0);
  const double ht = t * 0.5;
  const double gap = std::max(1.2, t * 0.16);

  const double left = rect.left() + t * 0.35;
  const double right = rect.right() - t * 0.35;
  const double top = rect.top() + ht;
  const double mid = rect.center().y();
  const double bot = rect.bottom() - ht;

  auto make_h_seg = [&](double y) {
    const double l = left + ht + gap;
    const double r = right - ht - gap;
    QPolygonF poly;
    poly << slant_pt(l, y, cx, cy) << slant_pt(l + ht, y - ht, cx, cy)
         << slant_pt(r - ht, y - ht, cx, cy) << slant_pt(r, y, cx, cy)
         << slant_pt(r - ht, y + ht, cx, cy) << slant_pt(l + ht, y + ht, cx, cy);
    return poly;
  };

  auto make_v_seg = [&](double x, double y1, double y2) {
    const double t_y = y1 + ht + gap;
    const double b_y = y2 - ht - gap;
    QPolygonF poly;
    poly << slant_pt(x, t_y, cx, cy) << slant_pt(x + ht, t_y + ht, cx, cy)
         << slant_pt(x + ht, b_y - ht, cx, cy) << slant_pt(x, b_y, cx, cy)
         << slant_pt(x - ht, b_y - ht, cx, cy) << slant_pt(x - ht, t_y + ht, cx, cy);
    return poly;
  };

  const std::array<QPolygonF, 7> polys = {
    make_h_seg(top),             // A
    make_v_seg(right, top, mid), // B
    make_v_seg(right, mid, bot), // C
    make_h_seg(bot),             // D
    make_v_seg(left, mid, bot),  // E
    make_v_seg(left, top, mid),  // F
    make_h_seg(mid),             // G
  };

  const std::uint8_t mask = segment_mask_for(ch);

  painter.setPen(Qt::NoPen);
  for (std::size_t i = 0; i < 7U; ++i) {
    const bool lit = ((mask >> i) & 1U) != 0U;
    if (!lit) {
      painter.setBrush(ghost_color);
      painter.drawPolygon(polys[i]);
    }
  }

  for (std::size_t i = 0; i < 7U; ++i) {
    const bool lit = ((mask >> i) & 1U) != 0U;
    if (lit) {
      painter.setPen(
        QPen(glow_color, std::max(2.0, t * 0.45), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
      painter.setBrush(lit_color);
      painter.drawPolygon(polys[i]);
    }
  }
}

void DigitalBoardWidget::paintEvent(QPaintEvent * /*event*/) {
  QPainter painter(this);
  painter.setRenderHint(QPainter::Antialiasing, true);
  painter.setRenderHint(QPainter::TextAntialiasing, true);

  const auto pal = current_palette();
  const QRectF outer = QRectF(rect()).adjusted(2.0, 2.0, -2.0, -2.0);
  const double radius = compact_mode_ ? 10.0 : 14.0;

  // Background gradient
  QLinearGradient bg_grad(outer.topLeft(), outer.bottomLeft());
  bg_grad.setColorAt(0.0, pal.bg_top);
  bg_grad.setColorAt(1.0, pal.bg_bottom);

  painter.setPen(QPen(pal.bezel_border, compact_mode_ ? 1.5 : 2.0));
  painter.setBrush(bg_grad);
  painter.drawRoundedRect(outer, radius, radius);

  // Subtle horizontal LCD/CRT scanlines
  painter.setPen(QPen(QColor(255, 255, 255, 5), 1.0));
  for (int y = static_cast<int>(outer.top()) + 4; y < static_cast<int>(outer.bottom()) - 4;
       y += 4) {
    painter.drawLine(static_cast<int>(outer.left()) + 6, y, static_cast<int>(outer.right()) - 6, y);
  }

  if (!compact_mode_) {
    // Header row: Mode title on left, status badge on right
    QFont header_font(QStringLiteral("Fira Code"), 9, QFont::Bold);
    header_font.setStyleHint(QFont::Monospace);
    painter.setFont(header_font);

    painter.setPen(pal.sub_text);
    const QRectF header_rect(outer.left() + 18.0, outer.top() + 10.0, outer.width() - 36.0, 22.0);
    painter.drawText(header_rect, Qt::AlignLeft | Qt::AlignVCenter, mode_title_);

    const QString pill_text =
      (is_active_ ? QStringLiteral("● ") : QStringLiteral("○ ")) + status_text_;
    const QFontMetricsF hfm(header_font);
    const double pill_w = hfm.horizontalAdvance(pill_text) + 20.0;
    const QRectF pill_rect(header_rect.right() - pill_w, header_rect.top(), pill_w, 22.0);

    painter.setPen(QPen(pal.bezel_border, 1.0));
    painter.setBrush(is_active_ ? pal.glow : QColor(255, 255, 255, 12));
    painter.drawRoundedRect(pill_rect, 11.0, 11.0);
    painter.setPen(is_active_ || is_alert_ ? pal.primary : pal.sub_text);
    painter.drawText(pill_rect, Qt::AlignCenter, pill_text);
  } else {
    // Compact mode mini-header
    QFont mini_font(QStringLiteral("Fira Code"), 7, QFont::Bold);
    painter.setFont(mini_font);
    painter.setPen(pal.sub_text);
    const QRectF top_rect(outer.left() + 10.0, outer.top() + 4.0, outer.width() - 20.0, 14.0);
    painter.drawText(top_rect, Qt::AlignLeft | Qt::AlignVCenter, mode_title_);
    painter.setPen(is_active_ || is_alert_ ? pal.primary : pal.sub_text);
    painter.drawText(top_rect, Qt::AlignRight | Qt::AlignVCenter,
                     (is_active_ ? QStringLiteral("● ") : QStringLiteral("○ ")) + status_text_);
  }

  // Main Digits Area
  const double top_pad = compact_mode_ ? 20.0 : 40.0;
  const double bot_pad = compact_mode_ ? 14.0 : 46.0;
  const QRectF display_area(outer.left() + (compact_mode_ ? 10.0 : 22.0), outer.top() + top_pad,
                            outer.width() - (compact_mode_ ? 20.0 : 44.0),
                            outer.height() - top_pad - bot_pad);

  if (font_style_ == BoardFontStyle::Vector7Segment) {
    const QByteArray main_ascii = (prefix_sign_ + main_text_).toLatin1();
    const QByteArray frac_ascii = millis_text_.toLatin1();

    auto unit_weight = [](char c) noexcept { return (c == ':' || c == '.') ? 0.42 : 1.0; };

    double total_units = 0.0;
    for (const char c : main_ascii) {
      total_units += unit_weight(c);
    }
    constexpr double kFracScale = 0.56;
    for (const char c : frac_ascii) {
      total_units += unit_weight(c) * kFracScale;
    }

    const double max_unit_w = display_area.width() / std::max(1.0, total_units * 1.16);
    const double main_h = std::min(display_area.height() * 0.92, max_unit_w * 1.78);
    const double unit_w = main_h / 1.78;
    const double spacing = unit_w * 0.14;

    double total_draw_w = 0.0;
    for (const char c : main_ascii) {
      total_draw_w += unit_w * unit_weight(c) + spacing;
    }
    for (const char c : frac_ascii) {
      total_draw_w += (unit_w * kFracScale) * unit_weight(c) + (spacing * kFracScale);
    }

    double cur_x = display_area.center().x() - (total_draw_w * 0.5);
    const double main_top = display_area.center().y() - (main_h * 0.5);

    for (const char c : main_ascii) {
      const double cw = unit_w * unit_weight(c);
      const QRectF char_rect(cur_x, main_top, cw, main_h);
      draw_seven_segment_char(painter, char_rect, c, pal.primary, pal.ghost, pal.glow);
      cur_x += cw + spacing;
    }

    const double frac_h = main_h * kFracScale;
    const double frac_top = main_top + (main_h - frac_h);
    for (const char c : frac_ascii) {
      const double cw = (unit_w * kFracScale) * unit_weight(c);
      const QRectF char_rect(cur_x, frac_top, cw, frac_h);
      draw_seven_segment_char(painter, char_rect, c, pal.primary, pal.ghost, pal.glow);
      cur_x += cw + (spacing * kFracScale);
    }
  } else {
    const QString family = (font_style_ == BoardFontStyle::ElectroFontTTF)
                             ? electro_family_
                             : QStringLiteral("Fira Code");

    const QString full_str = prefix_sign_ + main_text_ + millis_text_;
    QString ghost_str = full_str;
    for (int i = 0; i < ghost_str.size(); ++i) {
      const QChar ch = ghost_str[i];
      if (ch.isDigit()) {
        ghost_str[i] = QLatin1Char('8');
      }
    }

    int pixel_size = static_cast<int>(display_area.height() * 0.80);
    QFont main_font(family);
    main_font.setBold(font_style_ == BoardFontStyle::MonospaceTabular);
    main_font.setPixelSize(std::max(14, pixel_size));

    QFontMetricsF fm(main_font);
    while (pixel_size > 14 && fm.horizontalAdvance(full_str) > display_area.width() * 0.96) {
      pixel_size -= 2;
      main_font.setPixelSize(pixel_size);
      fm = QFontMetricsF(main_font);
    }

    painter.setFont(main_font);
    if (font_style_ == BoardFontStyle::ElectroFontTTF) {
      painter.setPen(pal.ghost);
      painter.drawText(display_area, Qt::AlignCenter, ghost_str);
    }
    painter.setPen(pal.glow);
    painter.drawText(display_area.translated(0.0, 1.5), Qt::AlignCenter, full_str);
    painter.setPen(pal.primary);
    painter.drawText(display_area, Qt::AlignCenter, full_str);
  }

  // Footer info (full mode)
  if (!compact_mode_) {
    QFont sub_font(QStringLiteral("Fira Code"), 9, QFont::Medium);
    painter.setFont(sub_font);
    painter.setPen(pal.sub_text);
    const QRectF footer_rect(outer.left() + 18.0, outer.bottom() - 36.0, outer.width() - 36.0,
                             20.0);
    painter.drawText(footer_rect, Qt::AlignLeft | Qt::AlignVCenter, sub_left_);
    painter.drawText(footer_rect, Qt::AlignRight | Qt::AlignVCenter, sub_right_);
  }

  // Bottom LED Progress Bar
  if (show_progress_) {
    const double bar_h = compact_mode_ ? 4.0 : 6.0;
    const QRectF track_rect(outer.left() + (compact_mode_ ? 10.0 : 18.0),
                            outer.bottom() - (compact_mode_ ? 8.0 : 12.0),
                            outer.width() - (compact_mode_ ? 20.0 : 36.0), bar_h);
    painter.setPen(Qt::NoPen);
    painter.setBrush(pal.ghost);
    painter.drawRoundedRect(track_rect, bar_h * 0.5, bar_h * 0.5);

    if (progress_ > 0.001) {
      QRectF fill_rect = track_rect;
      fill_rect.setWidth(track_rect.width() * progress_);
      painter.setBrush(pal.primary);
      painter.drawRoundedRect(fill_rect, bar_h * 0.5, bar_h * 0.5);
    }
  }
}

} // namespace sw::gui
