// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdint>

#include <QColor>
#include <QPushButton>

namespace sp::ui {

// Push button showing a color swatch; opens QColorDialog (with alpha).
class ColorButton : public QPushButton {
	Q_OBJECT

public:
	explicit ColorButton(QWidget *parent = nullptr);

	QColor color() const { return color_; }
	void setColor(const QColor &c);

	std::uint32_t argb() const { return color_.rgba(); }
	void setArgb(std::uint32_t v) { setColor(QColor::fromRgba(v)); }

signals:
	void colorChanged();

private:
	void pick();
	QColor color_{Qt::white};
};

} // namespace sp::ui
