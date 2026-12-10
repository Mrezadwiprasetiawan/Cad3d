#pragma once

#include <QColor>
#include <QEvent>

class QApplication;

namespace ui {

struct Theme {
    QColor background{0x1b, 0x1d, 0x23};
    QColor surface{0x23, 0x26, 0x2e};
    QColor surfaceAlt{0x2d, 0x31, 0x3b};
    QColor border{0x3a, 0x3f, 0x4b};
    QColor text{0xe6, 0xe8, 0xec};
    QColor textMuted{0x9a, 0xa0, 0xad};
    QColor accent{0x4c, 0x9a, 0xff};
    QColor danger{0xe5, 0x5b, 0x5b};

    QColor viewportBackground{0x14, 0x16, 0x1b};
    QColor gridMinor{0x26, 0x2a, 0x33};
    QColor gridMajor{0x3a, 0x40, 0x4d};
    QColor axisX{0xe5, 0x5b, 0x5b};
    QColor axisY{0x5b, 0xc2, 0x6a};
    QColor axisZ{0x4c, 0x9a, 0xff};
    QColor selection{0xff, 0xa8, 0x28};

    int spacing = 8;
    int padding = 12;
    int radius = 6;

    int progressBarHeight = 8;
    int spinnerSize = 48;
    int spinnerStroke = 4;
    int animationMs = 180;
    int spinMs = 1400;

    static Theme dark();
    static Theme light();

    static const Theme& current();
    static void set(const Theme& theme);
    static void apply(QApplication& app);

    static QEvent::Type changedEventType();
};

}  // namespace ui
