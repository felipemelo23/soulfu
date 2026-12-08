#include <assert.h>
#include <stdio.h>
#include "gamepad_logic.h"

static void test_axis_norm(void)
{
    assert(gp_axis_norm(4000, 5000) == 0.0f);
    assert(gp_axis_norm(-5000, 5000) == 0.0f);
    assert(gp_axis_norm(32767, 5000) > 0.99f);
    assert(gp_axis_norm(-32768, 5000) <= -1.0f);
}

static void test_trigger(void)
{
    assert(gp_trigger_down(16383) == 0);
    assert(gp_trigger_down(16384) == 1);
}

static void test_focus_pick(void)
{
    GpRect grid[4] = {{0,0,10,10},{20,0,30,10},{0,20,10,30},{20,20,30,30}};
    GpRect col[3] = {{0,0,10,10},{0,20,10,30},{30,40,60,50}};
    GpRect off[3] = {{0,0,10,10},{0,20,10,30},{9,20,19,30}};
    assert(gp_focus_pick(grid, 4, 0, GP_RIGHT) == 1);
    assert(gp_focus_pick(grid, 4, 0, GP_DOWN) == 2);
    assert(gp_focus_pick(grid, 4, 0, GP_UP) == 0);
    assert(gp_focus_pick(grid, 4, 0, GP_LEFT) == 0);
    assert(gp_focus_pick(grid, 4, 3, GP_LEFT) == 2);
    assert(gp_focus_pick(grid, 4, 3, GP_UP) == 1);
    assert(gp_focus_pick(col, 3, 0, GP_DOWN) == 1);
    assert(gp_focus_pick(off, 3, 0, GP_DOWN) == 1);
    assert(gp_focus_pick(grid, 0, 0, GP_DOWN) == -1);
    assert(gp_focus_pick(grid, 2, 99, GP_DOWN) == 0);
}

static void test_repeat_fire(void)
{
    int timer = 0, i, fired[40];
    for(i = 0; i < 40; i++) fired[i] = gp_repeat_fire(1, &timer);
    assert(fired[0] == 1);
    for(i = 1; i < 15; i++) assert(fired[i] == 0);
    assert(fired[15] == 1);
    assert(fired[16] == 0 && fired[18] == 0);
    assert(fired[19] == 1);
    assert(fired[23] == 1);
    assert(gp_repeat_fire(0, &timer) == 0);
    assert(gp_repeat_fire(1, &timer) == 1);
}

static void test_repeat_fire_ms(void)
{
    unsigned int next = 0;
    assert(gp_repeat_fire_ms(1, 1000, &next, 400, 150) == 1);
    assert(gp_repeat_fire_ms(1, 1100, &next, 400, 150) == 0);
    assert(gp_repeat_fire_ms(1, 1399, &next, 400, 150) == 0);
    assert(gp_repeat_fire_ms(1, 1400, &next, 400, 150) == 1);
    assert(gp_repeat_fire_ms(1, 1500, &next, 400, 150) == 0);
    assert(gp_repeat_fire_ms(1, 1550, &next, 400, 150) == 1);
    assert(gp_repeat_fire_ms(0, 1560, &next, 400, 150) == 0);
    assert(gp_repeat_fire_ms(1, 1570, &next, 400, 150) == 1);
}

int main(void)
{
    test_axis_norm();
    test_trigger();
    test_focus_pick();
    test_repeat_fire();
    test_repeat_fire_ms();
    printf("OK\n");
    return 0;
}
