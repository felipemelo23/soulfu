// Pure gamepad logic (no SDL): axis handling, focus neighbour picking, key repeat.
// Tested by tests/test_gamepad_logic.c (make test).
#ifndef GAMEPAD_LOGIC_H
#define GAMEPAD_LOGIC_H

// Virtual button indices (fit in MAX_JOYSTICK_BUTTON == 16)...
#define GP_BTN_A      0
#define GP_BTN_B      1
#define GP_BTN_X      2
#define GP_BTN_Y      3
#define GP_BTN_LB     4
#define GP_BTN_RB     5
#define GP_BTN_BACK   6
#define GP_BTN_START  7
#define GP_BTN_L3     8
#define GP_BTN_R3     9
#define GP_BTN_DUP    10
#define GP_BTN_DDOWN  11
#define GP_BTN_DLEFT  12
#define GP_BTN_DRIGHT 13
#define GP_BTN_LT     14
#define GP_BTN_RT     15

typedef struct { float x0, y0, x1, y1; } GpRect;
enum { GP_UP, GP_DOWN, GP_LEFT, GP_RIGHT };

// Raw SDL axis value to -1.0..1.0, zero inside the dead zone...
static inline float gp_axis_norm(int raw, int deadzone)
{
    if(raw < -deadzone) return (raw + deadzone) / (32768.0f - deadzone);
    if(raw > deadzone)  return (raw - deadzone) / (32768.0f - deadzone);
    return 0.0f;
}

static inline int gp_trigger_down(int raw)
{
    return raw >= 16384;
}

// Pick the rectangle to move the focus to...  Returns current if nothing lies in that direction...
static inline int gp_focus_pick(const GpRect* rects, int count, int current, int dir)
{
    int i, best;
    float cx, cy, dx, dy, along, lateral, score, best_score;

    if(count <= 0) return -1;
    if(current < 0 || current >= count) return 0;

    cx = (rects[current].x0 + rects[current].x1) * 0.5f;
    cy = (rects[current].y0 + rects[current].y1) * 0.5f;
    best = current;
    best_score = 0.0f;
    for(i = 0; i < count; i++)
    {
        if(i == current) continue;
        dx = (rects[i].x0 + rects[i].x1) * 0.5f - cx;
        dy = (rects[i].y0 + rects[i].y1) * 0.5f - cy;
        if(dir == GP_UP)         { along = -dy; lateral = dx; }
        else if(dir == GP_DOWN)  { along =  dy; lateral = dx; }
        else if(dir == GP_LEFT)  { along = -dx; lateral = dy; }
        else                     { along =  dx; lateral = dy; }
        if(along <= 0.0f) continue;
        if(lateral < 0.0f) lateral = -lateral;
        score = along + 2.0f * lateral;
        if(best == current || score < best_score)
        {
            best = i;
            best_score = score;
        }
    }
    return best;
}

// Returns 1 on the first held frame, again after 15 frames, then every 4...
static inline int gp_repeat_fire(int held, int* timer)
{
    int t;
    if(!held) { *timer = 0; return 0; }
    t = (*timer)++;
    if(t == 0) return 1;
    if(t >= 15 && ((t - 15) % 4) == 0) return 1;
    return 0;
}

// Time based repeat (frame rate can be anything): fires on the first held frame, again after 'first' ms,
// then every 'rate' ms.  *next is the time of the next shot (0 = not started)...
static inline int gp_repeat_fire_ms(int held, unsigned int now, unsigned int* next, unsigned int first, unsigned int rate)
{
    if(!held) { *next = 0; return 0; }
    if(*next == 0) { *next = now + first; return 1; }
    if(now >= *next) { *next = now + rate; return 1; }
    return 0;
}

#endif
