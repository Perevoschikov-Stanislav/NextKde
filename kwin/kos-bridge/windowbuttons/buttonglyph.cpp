#include "buttonglyph.h"

#include <QPainter>
#include <QPainterPath>

namespace KOS
{

namespace
{

// Breeze's negative red, so the close backdrop matches the KDE colour scheme.
const QColor CloseBackdrop(0xda, 0x44, 0x53);

QColor ink(bool dark, bool strong)
{
    const int alpha = strong ? 0xd8 : 0x80;
    return dark ? QColor(255, 255, 255, alpha) : QColor(0, 0, 0, alpha);
}

QColor neutralBackdrop(bool dark)
{
    return dark ? QColor(255, 255, 255, 0x2e) : QColor(0, 0, 0, 0x1f);
}

} // namespace

void drawLight(QPainter &painter, const QRectF &dot, Type type, bool active,
               bool dark, bool hovered, bool maximized, bool showGlyph)
{
    const bool closeHovered = hovered && type == Close;
    if (hovered) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(closeHovered ? CloseBackdrop : neutralBackdrop(dark));
        painter.drawEllipse(dot);
    }

    if (!showGlyph) {
        return;
    }

    // The dot is square and is the button size: every proportion below is of its width.
    const qreal size = dot.width();
    QPen pen(closeHovered ? QColor(Qt::white) : ink(dark, active || hovered));
    pen.setWidthF(size * 0.1);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::MiterJoin);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);

    const qreal inset = size * 0.27;
    const QRectF glyph = dot.adjusted(inset, inset, -inset, -inset);

    // A mark of several strokes is one path, so the translucent pen does not darken where they meet.
    switch (type) {
    case Close: {
        QPainterPath cross;
        cross.moveTo(glyph.topLeft());
        cross.lineTo(glyph.bottomRight());
        cross.moveTo(glyph.topRight());
        cross.lineTo(glyph.bottomLeft());
        painter.drawPath(cross);
        break;
    }
    case Minimize:
        painter.drawLine(QPointF(glyph.left(), glyph.center().y()),
                         QPointF(glyph.right(), glyph.center().y()));
        break;
    case Maximize:
        if (maximized) {
            // Restore: a front square with the corner of a second one showing behind it.
            const qreal offset = glyph.width() * 0.3;
            QPainterPath restore;
            restore.addRect(glyph.adjusted(0, offset, -offset, 0));
            restore.moveTo(glyph.left() + offset, glyph.top() + offset);
            restore.lineTo(glyph.left() + offset, glyph.top());
            restore.lineTo(glyph.topRight());
            restore.lineTo(glyph.right(), glyph.bottom() - offset);
            restore.lineTo(glyph.right() - offset, glyph.bottom() - offset);
            painter.drawPath(restore);
        } else {
            painter.drawRect(glyph);
        }
        break;
    case TypeCount:
        break;
    }
}

} // namespace KOS
