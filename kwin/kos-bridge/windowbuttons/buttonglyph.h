#pragma once

#include <QRectF>

class QPainter;

namespace KOS
{

// One of the three lights. `Type` is what a light *is* -- its colour, its mark,
// the action it performs -- and where it sits is a separate decision, which
// lives in ButtonRenderer::typeAt and nowhere else, so the same three lights can
// be laid out in any order without touching any of this.
enum Type { Close = 0, Minimize = 1, Maximize = 2, TypeCount = 3 };

// Draw one button filling `dot`: a monochrome mark, over a round backdrop only while `hovered`.
// `dark` is the tone of the panel under the button; the mark takes the opposite one, fainter
// while the window is not `active`, and `maximized` turns the maximize mark into restore.
//
// Deliberately free of KWin headers, like panelgeometry.h and windowrules.h.
// The mark inside a light is pure QPainter geometry over a rectangle, and being
// able to draw it without a compositor is the point of it being a unit of its
// own: preview/glyph_preview.cpp renders these lights to a PNG in about a
// second, with no effect to build, install, or restart a compositor for. That
// loop is the reason the code lives here rather than inline in buildPanel() --
// a mark that can only be looked at by installing the effect is a mark that
// gets tuned blind.
void drawLight(QPainter &painter, const QRectF &dot, Type type, bool active,
               bool dark, bool hovered, bool maximized, bool showGlyph = true);

} // namespace KOS
