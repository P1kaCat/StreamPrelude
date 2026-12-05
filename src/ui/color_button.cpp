// SPDX-License-Identifier: GPL-2.0-or-later
#include "ui/color_button.hpp"

#include <QColorDialog>
#include <QPainter>
#include <QPixmap>

namespace sp::ui {

ColorButton::ColorButton(QWidget *parent) : QPushButton(parent)
{
	setMinimumWidth(56);
	connect(this, &QPushButton::clicked, this, &ColorButton::pick);
	setColor(color_);
}

void ColorButton::setColor(const QColor &c)
{
	color_ = c;
	QPixmap pm(28, 14);
	pm.fill(Qt::transparent);
	{
		QPainter p(&pm);
		p.fillRect(pm.rect(), c);
		p.setPen(palette().color(QPalette::Mid));
		p.drawRect(pm.rect().adjusted(0, 0, -1, -1));
	}
	setIcon(QIcon(pm));
	setIconSize(pm.size());
	setToolTip(c.name(QColor::HexArgb));
}

void ColorButton::pick()
{
	const QColor c = QColorDialog::getColor(color_, this, QString(), QColorDialog::ShowAlphaChannel);
	if (!c.isValid() || c == color_)
		return;
	setColor(c);
	emit colorChanged();
}

} // namespace sp::ui
