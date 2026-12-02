// Race loading screen (FUN_0046ce90 drawLoading(percent), docs/re/screens/loading.md): one blocking frame per call
// with menu\loading\loading.jpg and the three-piece bar (32 + percent*7.36 + 32 px at y 538 of the 800x600 canvas).
#pragma once

#include "ui/painter.h"

namespace hr::ui {

class LoadingScreen {
public:
    explicit LoadingScreen(Painter& painter) : painter_(painter) {}
    // beginFrame .. endFrame on the painter's renderer. Calls are monotonic in the original (each bar covers the
    // previous one), so redrawing the current bar over the backdrop is identical to its persistent canvas.
    void draw(int percent, int winW, int winH);

private:
    Painter& painter_;
};

} // namespace hr::ui
