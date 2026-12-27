// GraphX with the C++ library: bouncing balls, and a sky that changes by its palette.
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>
#include <graphx.h>
#include <keypadc.h>
#include <sys/util.h>

namespace {

constexpr int sky = 1, sky_colors = 60, first_ball = 100;

struct Ball {
    float x, y, vx, vy;
    int radius;

    void move()
    {
        vy += 0.12f;
        x += vx;
        y += vy;
        if (x < radius || x > GFX_LCD_WIDTH - 1 - radius) { vx = -vx; x += vx; }
        if (y > GFX_LCD_HEIGHT - 1 - radius) { vy = -vy * 0.98f; y = GFX_LCD_HEIGHT - 1 - radius; }
    }
    void draw(int color) const
    {
        gfx_SetColor(color);
        gfx_FillCircle(int(x), int(y), radius);
        gfx_SetColor(gfx_white);
        gfx_FillCircle(int(x) - radius / 3, int(y) - radius / 3, radius / 5);
    }
};

Ball random_ball()
{
    return { float(randInt(40, 280)), float(randInt(20, 90)), float(randInt(1, 30)) / 10 - 1.5f, 0, int(randInt(6, 20)) };
}

// The sky is drawn once per frame with fixed indexes. Only their colors change.
void color_sky(float time)
{
    for (int i = 0; i < sky_colors; i++) {
        float glow = 0.5f + 0.5f * std::sin(time + i * 0.05f);
        gfx_palette[sky + i] = gfx_RGBTo1555(int(40 + 150 * glow), int(30 + i), int(150 - 90 * glow));
    }
}

}

int main()
{
    std::vector<Ball> balls;
    bool was_down = false;

    gfx_Begin();
    gfx_SetDrawBuffer();
    gfx_SetTextTransparentColor(0);
    gfx_SetTextBGColor(0);
    gfx_SetTextFGColor(gfx_white);
    for (int i = 0; i < 50; i++) gfx_palette[first_ball + i] = gfx_RGBTo1555(120 + i * 73 % 130, 120 + i * 41 % 130, 120 + i * 97 % 130);
    std::generate_n(std::back_inserter(balls), 5, random_ball);

    for (float time = 0;; time += 0.03f) {
        kb_Scan();
        if (kb_IsDown(kb_KeyClear)) break;
        bool down = kb_IsDown(kb_KeyUp) || kb_IsDown(kb_KeyDown);
        if (down && !was_down) {
            if (kb_IsDown(kb_KeyUp) && balls.size() < 50) balls.push_back(random_ball());
            if (kb_IsDown(kb_KeyDown) && !balls.empty()) balls.pop_back();
        }
        was_down = down;

        color_sky(time);
        for (int i = 0; i < sky_colors; i++) {
            gfx_SetColor(sky + i);
            gfx_FillRectangle_NoClip(0, i * 4, GFX_LCD_WIDTH, 4);
        }
        int color = first_ball;
        for (Ball &ball : balls) {
            ball.move();
            ball.draw(color++);
        }
        gfx_PrintStringXY((std::to_string(balls.size()) + " balls. UP and DOWN change that.").c_str(), 4, 4);
        gfx_SwapDraw();
    }
    gfx_End();
}
