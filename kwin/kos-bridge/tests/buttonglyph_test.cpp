#include "windowbuttons/buttonglyph.h"

#include <QColor>
#include <QImage>
#include <QPainter>

#include <cstdio>
#include <cstdlib>
#include <initializer_list>

using namespace KOS;

namespace
{
int checks = 0, failures = 0;
#define CHECK(expr) do { ++checks; if (!(expr)) { ++failures; std::fprintf(stderr, "%d: %s\n", __LINE__, #expr); } } while (false)

// The shipped button size at the renderer's supersampling factor.
constexpr qreal Size = 14.0;
constexpr int Scale = 4;

struct Light {
    Type type = Close;
    bool active = true;
    bool dark = true;
    bool hovered = false;
    bool maximized = false;
    bool showGlyph = true;
};

QImage render(const Light &light)
{
    QImage image(int(Size * Scale), int(Size * Scale), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.scale(Scale, Scale);
    drawLight(painter, QRectF(0, 0, Size, Size), light.type, light.active, light.dark,
              light.hovered, light.maximized, light.showGlyph);
    painter.end();
    return image.convertToFormat(QImage::Format_ARGB32);
}

// Coordinates are logical pixels inside the button.
QColor at(const QImage &image, qreal x, qreal y)
{
    return QColor::fromRgba(image.pixel(int(x * Scale), int(y * Scale)));
}

int inkedIn(const QImage &image, const QRectF &logical, int minAlpha = 0x40)
{
    int count = 0;
    for (int y = int(logical.top() * Scale); y < int(logical.bottom() * Scale); ++y) {
        for (int x = int(logical.left() * Scale); x < int(logical.right() * Scale); ++x) {
            count += qAlpha(image.pixel(x, y)) > minAlpha ? 1 : 0;
        }
    }
    return count;
}

const QRectF Whole(0, 0, Size, Size);
// Inside the circle, clear of every mark.
constexpr qreal BackdropX = 7.0, BackdropY = 1.5;

// Every mark stays clear of a band along each edge: anything there is a disc or a ring.
bool edgeBandsEmpty(const QImage &image)
{
    constexpr qreal Band = 2.5;
    return inkedIn(image, QRectF(0, 0, Size, Band), 0) == 0
        && inkedIn(image, QRectF(0, Size - Band, Size, Band), 0) == 0
        && inkedIn(image, QRectF(0, 0, Band, Size), 0) == 0
        && inkedIn(image, QRectF(Size - Band, 0, Band, Size), 0) == 0;
}

bool gray(const QColor &c)
{
    return std::abs(c.red() - c.green()) <= 8 && std::abs(c.green() - c.blue()) <= 8;
}

void noBackdropWithoutHover()
{
    for (Type type : {Close, Minimize, Maximize}) {
        for (bool dark : {true, false}) {
            const QImage image = render({.type = type, .dark = dark});
            CHECK(edgeBandsEmpty(image));
            CHECK(inkedIn(image, Whole) > 0);
        }
    }
}

void inkFollowsTitleBar()
{
    const QColor onDark = at(render({.type = Minimize, .dark = true}), 7, 7);
    CHECK(onDark.alpha() > 0x80);
    CHECK(onDark.red() > 0xd0 && onDark.green() > 0xd0 && onDark.blue() > 0xd0);

    const QColor onLight = at(render({.type = Minimize, .dark = false}), 7, 7);
    CHECK(onLight.alpha() > 0x80);
    CHECK(onLight.red() < 0x40 && onLight.green() < 0x40 && onLight.blue() < 0x40);
}

void inactiveIsFainter()
{
    for (bool dark : {true, false}) {
        const int active = at(render({.type = Minimize, .dark = dark}), 7, 7).alpha();
        const int inactive = at(render({.type = Minimize, .active = false, .dark = dark}), 7, 7).alpha();
        CHECK(inactive < active);
        CHECK(inactive > 0x30);
    }
}

void crossingIsNotDenser()
{
    for (bool dark : {true, false}) {
        const QImage image = render({.type = Close, .dark = dark});
        CHECK(std::abs(at(image, 7, 7).alpha() - at(image, 5, 5).alpha()) <= 2);
    }
}

void closeHoverIsRed()
{
    for (bool dark : {true, false}) {
        const QImage image = render({.type = Close, .dark = dark, .hovered = true});
        const QColor backdrop = at(image, BackdropX, BackdropY);
        CHECK(backdrop.alpha() == 0xff);
        CHECK(backdrop.red() > 0xb0 && backdrop.green() < 0x70 && backdrop.blue() < 0x80);
        // On one stroke of the cross, away from where the two strokes overlap.
        const QColor mark = at(image, 5, 5);
        CHECK(mark.red() > 0xf0 && mark.green() > 0xf0 && mark.blue() > 0xf0);
    }
}

void otherHoverIsNeutral()
{
    for (Type type : {Minimize, Maximize}) {
        for (bool dark : {true, false}) {
            const QColor backdrop = at(render({.type = type, .dark = dark, .hovered = true}),
                                       BackdropX, BackdropY);
            CHECK(backdrop.alpha() > 0);
            CHECK(gray(backdrop));
        }
    }
}

void maximizeIsSquareOutline()
{
    const QImage image = render({.type = Maximize});
    CHECK(at(image, 7, 7).alpha() == 0);
    CHECK(inkedIn(image, QRectF(1.5, 1.5, 2.5, 2.5)) > 0);
    CHECK(inkedIn(image, QRectF(10, 10, 2.5, 2.5)) > 0);
}

void restoreDiffersFromMaximize()
{
    const QImage image = render({.type = Maximize, .maximized = true});
    CHECK(inkedIn(image, QRectF(1.5, 1.5, 2.5, 2.5)) == 0);
    CHECK(inkedIn(image, Whole) > 0);
}

void hiddenGlyphDrawsNothing()
{
    for (Type type : {Close, Minimize, Maximize}) {
        CHECK(inkedIn(render({.type = type, .showGlyph = false}), Whole, 0) == 0);
        CHECK(inkedIn(render({.type = type, .showGlyph = true}), Whole) > 0);
    }
}

} // namespace

int main()
{
    noBackdropWithoutHover();
    inkFollowsTitleBar();
    inactiveIsFainter();
    crossingIsNotDenser();
    closeHoverIsRed();
    otherHoverIsNeutral();
    maximizeIsSquareOutline();
    restoreDiffersFromMaximize();
    hiddenGlyphDrawsNothing();
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
