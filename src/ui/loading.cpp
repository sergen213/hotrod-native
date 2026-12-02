#include "ui/loading.h"

namespace hr::ui {

void LoadingScreen::draw(int percent, int winW, int winH)
{
    auto* r = painter_.renderer();
    if (!r || !r->beginFrame({0, 0, 0, 1})) return;
    painter_.begin(winW, winH);
    painter_.draw(painter_.texture("menu\\loading\\loading.jpg"), 0, 0, false);
    if (percent != 0) {
        const float len = static_cast<float>((percent * 736) / 100); // integer math as drawLoading+0x46 0x46ced6
        const float y = 538;
        painter_.draw(painter_.texture("menu\\loading\\Loading_bar_Left.jpg"), 0, y, true);
        painter_.drawScaled(painter_.texture("menu\\loading\\Loading_bar_Center.jpg"), 32, y, len, 32, true);
        painter_.draw(painter_.texture("menu\\loading\\Loading_bar_Right.jpg"), 32 + len, y, true);
    }
    r->endFrame();
}

} // namespace hr::ui
