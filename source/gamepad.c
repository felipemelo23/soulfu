// <FM> Gamepad support: SDL_GameController input layer (see docs/superpowers/specs/2026-12-08-gamepad-support-design.md).
//      Gamepads fill the same joystick_* arrays as old joysticks, using the fixed GP_BTN_* button indices.

//-------------------------------------------------------------------------------------------
int gamepad_slot_from_instance(int instance_id)
{
    // <FM> Returns the joystick slot of an open gamepad, or -1...
    int i;

    repeat(i, MAX_JOYSTICK)
    {
        if(joystick_is_gamepad[i] && joystick_instance_id[i] == instance_id)
        {
            return i;
        }
    }
    return -1;
}

//-------------------------------------------------------------------------------------------
void gamepad_release_all(int slot)
{
    // <FM> Lets go of every button and stick, so nothing stays stuck after unplugging...
    int i;

    if(slot < 0 || slot >= MAX_JOYSTICK) return;
    repeat(i, MAX_JOYSTICK_BUTTON)
    {
        if(joystick_button_down[slot][i])
        {
            joystick_button_unpressed[slot][i] = TRUE;
        }
        joystick_button_down[slot][i] = FALSE;
    }
    joystick_position_xy[slot][X] = 0.0f;
    joystick_position_xy[slot][Y] = 0.0f;
    joystick_camera_xy[slot][X] = 0.0f;
    joystick_camera_xy[slot][Y] = 0.0f;
    joystick_trigger_down[slot][0] = FALSE;
    joystick_trigger_down[slot][1] = FALSE;
}

//-------------------------------------------------------------------------------------------
void gamepad_open(int device_index, int slot)
{
    SDL_GameController* controller;

    if(slot < 0 || slot >= MAX_JOYSTICK) return;
    controller = SDL_GameControllerOpen(device_index);
    if(controller == NULL)
    {
        log_message("INFO:     %d...  Couldn't open gamepad (%s)", device_index, SDL_GetError());
        return;
    }
    joystick_structure[slot] = controller;
    joystick_is_gamepad[slot] = TRUE;
    joystick_instance_id[slot] = SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(controller));
    gamepad_release_all(slot);
    if(num_joystick < slot+1)
    {
        num_joystick = slot+1;
    }
    log_message("INFO:     %d...  %s (gamepad, slot %d)", device_index, SDL_GameControllerName(controller), slot);
}

//-------------------------------------------------------------------------------------------
void gamepad_close(int slot)
{
    if(slot < 0 || slot >= MAX_JOYSTICK) return;
    if(joystick_is_gamepad[slot] && joystick_structure[slot] != NULL)
    {
        gamepad_release_all(slot);
        SDL_GameControllerClose(joystick_structure[slot]);
        log_message("INFO:   Gamepad in slot %d removed", slot);
    }
    joystick_structure[slot] = NULL;
    joystick_is_gamepad[slot] = FALSE;
    joystick_instance_id[slot] = -1;
}

//-------------------------------------------------------------------------------------------
static int gamepad_button_index(int sdl_button)
{
    switch(sdl_button)
    {
        case SDL_CONTROLLER_BUTTON_A:             return GP_BTN_A;
        case SDL_CONTROLLER_BUTTON_B:             return GP_BTN_B;
        case SDL_CONTROLLER_BUTTON_X:             return GP_BTN_X;
        case SDL_CONTROLLER_BUTTON_Y:             return GP_BTN_Y;
        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:  return GP_BTN_LB;
        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return GP_BTN_RB;
        case SDL_CONTROLLER_BUTTON_BACK:          return GP_BTN_BACK;
        case SDL_CONTROLLER_BUTTON_START:         return GP_BTN_START;
        case SDL_CONTROLLER_BUTTON_LEFTSTICK:     return GP_BTN_L3;
        case SDL_CONTROLLER_BUTTON_RIGHTSTICK:    return GP_BTN_R3;
        case SDL_CONTROLLER_BUTTON_DPAD_UP:       return GP_BTN_DUP;
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN:     return GP_BTN_DDOWN;
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT:     return GP_BTN_DLEFT;
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:    return GP_BTN_DRIGHT;
    }
    return -1;
}

//-------------------------------------------------------------------------------------------
static void gamepad_set_button(int slot, int button, int down)
{
    if(button < 0 || button >= MAX_JOYSTICK_BUTTON) return;
    if(down)
    {
        if(!joystick_button_down[slot][button])
        {
            joystick_button_pressed[slot][button] = TRUE;
        }
        joystick_button_down[slot][button] = TRUE;
    }
    else
    {
        if(joystick_button_down[slot][button])
        {
            joystick_button_unpressed[slot][button] = TRUE;
        }
        joystick_button_down[slot][button] = FALSE;
    }
#ifdef DEVTOOL
    log_message("INFO:   gamepad %d button %d %s", slot, button, down ? "down" : "up");
#endif
}

//-------------------------------------------------------------------------------------------
int gamepad_handle_event(SDL_Event* event)
{
    // <FM> Returns TRUE if the event was a gamepad event (and has been handled)...
    int slot, i, trigger;

    switch(event->type)
    {
        case SDL_CONTROLLERBUTTONDOWN:
        case SDL_CONTROLLERBUTTONUP:
            slot = gamepad_slot_from_instance(event->cbutton.which);
            if(slot >= 0)
            {
                gamepad_set_button(slot, gamepad_button_index(event->cbutton.button), event->type == SDL_CONTROLLERBUTTONDOWN);
            }
            return TRUE;
        case SDL_CONTROLLERAXISMOTION:
            slot = gamepad_slot_from_instance(event->caxis.which);
            if(slot >= 0)
            {
                switch(event->caxis.axis)
                {
                    case SDL_CONTROLLER_AXIS_LEFTX:  joystick_position_xy[slot][X] = gp_axis_norm(event->caxis.value, JOY_TOLERANCE);  break;
                    case SDL_CONTROLLER_AXIS_LEFTY:  joystick_position_xy[slot][Y] = gp_axis_norm(event->caxis.value, JOY_TOLERANCE);  break;
                    case SDL_CONTROLLER_AXIS_RIGHTX: joystick_camera_xy[slot][X] = gp_axis_norm(event->caxis.value, JOY_TOLERANCE);  break;
                    case SDL_CONTROLLER_AXIS_RIGHTY: joystick_camera_xy[slot][Y] = gp_axis_norm(event->caxis.value, JOY_TOLERANCE);  break;
                    case SDL_CONTROLLER_AXIS_TRIGGERLEFT:
                    case SDL_CONTROLLER_AXIS_TRIGGERRIGHT:
                        trigger = (event->caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT);
                        i = gp_trigger_down(event->caxis.value);
                        joystick_trigger_down[slot][trigger] = i;
                        gamepad_set_button(slot, trigger ? GP_BTN_RT : GP_BTN_LT, i);
                        break;
                }
            }
            return TRUE;
        case SDL_CONTROLLERDEVICEADDED:
            // SDL also reports controllers that were already plugged in at startup, so skip the open ones...
            if(SDL_GameControllerFromInstanceID(SDL_JoystickGetDeviceInstanceID(event->cdevice.which)) == NULL)
            {
                repeat(slot, MAX_JOYSTICK)
                {
                    if(joystick_structure[slot] == NULL)
                    {
                        gamepad_open(event->cdevice.which, slot);
                        break;
                    }
                }
            }
            return TRUE;
        case SDL_CONTROLLERDEVICEREMOVED:
            gamepad_close(gamepad_slot_from_instance(event->cdevice.which));
            return TRUE;
        case SDL_CONTROLLERDEVICEREMAPPED:
            return TRUE;
    }
    return FALSE;
}


//-------------------------------------------------------------------------------------------
// Menu navigation by focus...  Widgets register their rectangle while the windows are drawn.  After
// input is read, the focus moves, and the mouse is put on the focused widget so the usual mouse
// code handles hover, alt text and clicks (A button == left mouse button)...
#define GP_KIND_BUTTON 0
#define GP_KIND_LIST   1
#define GP_KIND_SLIDER 2
#define GP_KIND_INPUT  3
#define GP_KIND_SLIDER_V 4
#define GP_KIND_ITEM   5      // Inventory/equipment slot: A picks up, A again drops...
#define GP_UI_MAX 256

typedef struct
{
    GpRect rect;
    int kind;
    unsigned char* object;
    unsigned short item;
    int sub;                  // Row inside an expanded list (0 for everything else)...
} GpWidget;

GpWidget gp_ui_widgets[GP_UI_MAX];
int gp_ui_count = 0;
float gp_cursor_speed = 1.0f;                // Set from the settings window (SYS_CURSORSPEED)...
unsigned char gp_ui_cursor = FALSE;          // TRUE after L3/R3 outside menus: the right stick moves the mouse cursor...
unsigned char gp_ui_free = FALSE;            // TRUE in a menu while the right stick is driving the cursor (focus is off)...
unsigned char gp_ui_active = FALSE;          // TRUE while the gamepad is driving the menus...
unsigned char gp_ui_pad_used = FALSE;        // FALSE after the real mouse moves, TRUE after any gamepad input...
unsigned char gp_ui_mouse_moved = FALSE;     // Set by input_read() on real mouse motion...
unsigned char* gp_ui_focus_object = NULL;
unsigned short gp_ui_focus_item = NO_ITEM;
int gp_ui_focus_sub = 0;
int gp_ui_slider_step = 0;                   // -1 or +1 when the focused slider should move (read by WINDOWSLIDER)...
float gp_ui_last_x = 0.0f, gp_ui_last_y = 0.0f;  // Where the focus was last...
unsigned int gp_ui_dir_next = 0;
unsigned char gp_ui_holding = FALSE;        // The gamepad is holding the left mouse button (the stuck-button check must leave it alone)...
unsigned char gp_ui_hide_cursor = FALSE;    // Focus mode: the focus frame is the cursor, don't draw the arrow over the widget...
int gp_ui_dir_timer = 0;
int gp_ui_dir_last = -1;

//-------------------------------------------------------------------------------------------
unsigned char gp_ui_inventory_mask = 0;      // Bit per player: inventory/equipment panel open (WSTATUS asks via SYS_PADINVENTORY)...
unsigned char gp_ui_close_request = FALSE;   // B in an inventory panel: input_update turns it into an Items toggle...
unsigned char gp_ui_item_carried = FALSE;    // WSTATUS says an item is being dragged...
int gp_ui_drag_frames = 0;
unsigned char gp_ui_dragging = FALSE;        // An item is being carried (mouse button held on purpose)...
unsigned char* gp_ui_drag_object = NULL;
unsigned short gp_ui_drag_item = NO_ITEM;
int gp_ui_drag_sub = 0;
static unsigned char* gp_ui_wmain_start = NULL;
static unsigned char* gp_ui_wstatus_start = NULL;

static const char* gp_ui_game_windows[] = { "WFADER", "WSAVE", "WSETTING", "WCONTROL", "WLEAVE", "WSCREEN" };
#define GP_UI_GAME_WINDOWS 6

//-------------------------------------------------------------------------------------------
static int gp_ui_window_allowed(unsigned char* object)
{
    // Before a game starts, every window can be navigated.  During a game only real menus can (the HUD
    // windows like WSTATUS must not steal the gameplay buttons)...
    int i, window;
    unsigned char* index;
    unsigned char* start;

    if(!play_game_active) return TRUE;
    if(object < main_window_data[0] || object > main_window_data[MAX_WINDOW-1]) return FALSE;
    window = (object - main_window_data[0]) / WINDOW_SIZE;
    start = main_window_script_start[window];
    if(start == NULL) return FALSE;
    if(gp_ui_inventory_mask)
    {
        // Inventory/equipment panels (WSTATUS) can be navigated while they're open...
        if(gp_ui_wstatus_start == NULL)
        {
            index = sdf_find_filetype("WSTATUS", SDF_FILE_IS_RUN);
            if(index != NULL) gp_ui_wstatus_start = (unsigned char*) sdf_read_ptr(index);
        }
        if(start == gp_ui_wstatus_start) return TRUE;
    }
    repeat(i, GP_UI_GAME_WINDOWS)
    {
        index = sdf_find_filetype((char*) gp_ui_game_windows[i], SDF_FILE_IS_RUN);
        if(index != NULL && (unsigned char*) sdf_read_ptr(index) == start)
        {
            return TRUE;
        }
    }
    return FALSE;
}

//-------------------------------------------------------------------------------------------
unsigned char gp_ui_cursor_only_seen = FALSE;   // A WMAIN (main menu) widget was drawn this frame...

//-------------------------------------------------------------------------------------------
static int gp_ui_is_main_menu(unsigned char* object)
{
    // The main menu is driven with the cursor only (no focus navigation)...
    int window;
    unsigned char* index;

    if(object < main_window_data[0] || object > main_window_data[MAX_WINDOW-1]) return FALSE;
    if(gp_ui_wmain_start == NULL)
    {
        index = sdf_find_filetype("WMAIN", SDF_FILE_IS_RUN);
        if(index == NULL) return FALSE;
        gp_ui_wmain_start = (unsigned char*) sdf_read_ptr(index);
    }
    window = (object - main_window_data[0]) / WINDOW_SIZE;
    return (main_window_script_start[window] == gp_ui_wmain_start);
}

//-------------------------------------------------------------------------------------------
void gp_ui_register(int kind, float x0, float y0, float x1, float y1, unsigned char* object, unsigned short item, int sub)
{
    GpWidget* widget;

    if(gp_ui_is_main_menu(object))
    {
        gp_ui_cursor_only_seen = TRUE;
        return;
    }
    if(gp_ui_count < GP_UI_MAX && gp_ui_window_allowed(object))
    {
        widget = &gp_ui_widgets[gp_ui_count];
        widget->rect.x0 = x0;
        widget->rect.y0 = y0;
        widget->rect.x1 = x1;
        widget->rect.y1 = y1;
        widget->kind = kind;
        widget->object = object;
        widget->item = item;
        widget->sub = sub;
        gp_ui_count++;
    }
}

//-------------------------------------------------------------------------------------------
static int gp_ui_find_focus(void)
{
    // Returns the index of the focused widget in this frame's list, or -1...
    int i;

    repeat(i, gp_ui_count)
    {
        if(gp_ui_widgets[i].object == gp_ui_focus_object && gp_ui_widgets[i].item == gp_ui_focus_item && gp_ui_widgets[i].sub == gp_ui_focus_sub)
        {
            return i;
        }
    }
    return -1;
}

//-------------------------------------------------------------------------------------------
static int gp_ui_find_fallback(void)
{
    // The focused widget is gone (list closed, window closed...)...  Same widget but another row, else nearest to where it was...
    int i, best;
    float dx, dy, dist, best_dist;

    repeat(i, gp_ui_count)
    {
        if(gp_ui_widgets[i].object == gp_ui_focus_object && gp_ui_widgets[i].item == gp_ui_focus_item)
        {
            return i;
        }
    }
    best = 0;
    best_dist = 0.0f;
    repeat(i, gp_ui_count)
    {
        dx = (gp_ui_widgets[i].rect.x0 + gp_ui_widgets[i].rect.x1) * 0.5f - gp_ui_last_x;
        dy = (gp_ui_widgets[i].rect.y0 + gp_ui_widgets[i].rect.y1) * 0.5f - gp_ui_last_y;
        dist = dx*dx + dy*dy;
        if(i == 0 || dist < best_dist)
        {
            best = i;
            best_dist = dist;
        }
    }
    return best;
}

//-------------------------------------------------------------------------------------------
void gp_ui_draw_focus(void)
{
    // Draws a frame around the focused widget...  Called after the windows are drawn, before the mouse cursor...
    int i;
    float x0, y0, x1, y1, pulse;
    unsigned char fill[4], edge[4];
    int k;

    if(!gp_ui_active || gp_ui_free) return;
    i = gp_ui_find_focus();
    if(i < 0) return;
    if(gp_ui_widgets[i].kind == GP_KIND_ITEM) return;  // Inventory slots draw their own highlight...
    x0 = gp_ui_widgets[i].rect.x0 - 2.0f;
    y0 = gp_ui_widgets[i].rect.y0 - 2.0f;
    x1 = gp_ui_widgets[i].rect.x1 + 2.0f;
    y1 = gp_ui_widgets[i].rect.y1 + 2.0f;
    pulse = 0.5f + 0.5f * sinf(SDL_GetTicks() * 0.006f);
    fill[0] = 255;  fill[1] = 210;  fill[2] = 60;  fill[3] = (unsigned char) (40 + 40 * pulse);
    edge[0] = 255;  edge[1] = 225;  edge[2] = 110;  edge[3] = (unsigned char) (170 + 85 * pulse);
    display_texture_off();
    display_blend_trans();
    display_color_alpha(fill);
    display_start_fan();
    display_vertex_xy(x0, y0);  display_vertex_xy(x1, y0);  display_vertex_xy(x1, y1);  display_vertex_xy(x0, y1);
    display_end();
    display_color_alpha(edge);
    for(k = 0; k < 2; k++)
    {
        display_start_line_loop();
        display_vertex_xy(x0 + k, y0 + k);  display_vertex_xy(x1 - k, y0 + k);
        display_vertex_xy(x1 - k, y1 - k);  display_vertex_xy(x0 + k, y1 - k);
        display_end();
    }
    display_blend_off();
    display_texture_on();
}

//-------------------------------------------------------------------------------------------
void gp_ui_update(void)
{
    // Called once per frame after input_read()...  Uses (and then clears) the widget list of the frame just drawn...
    int slot, i, dir, held_dir, activity, a_pressed, a_released, b_pressed, typing, l3_down, x_pressed, x_released, rclick;
    float stick_x, stick_y, cursor_x, cursor_y, dt, left_x, left_y;
    int cursor_only, dpad;
    static unsigned int last_ticks = 0, last_activity = 0;
    static unsigned char* prev_object = NULL;
    static unsigned short prev_item = NO_ITEM;
    static int prev_sub = 0;
    static unsigned char prev_active = FALSE;
    int shown;
    unsigned int ticks;

    ticks = SDL_GetTicks();
    dt = (ticks - last_ticks) / 1000.0f;
    if(dt > 0.05f) dt = 0.05f;
    last_ticks = ticks;
    dir = -1;
    held_dir = -1;
    activity = FALSE;
    a_pressed = FALSE;
    a_released = FALSE;
    b_pressed = FALSE;
    l3_down = FALSE;
    x_pressed = FALSE;
    x_released = FALSE;
    cursor_x = 0.0f;
    cursor_y = 0.0f;
    left_x = 0.0f;
    left_y = 0.0f;
    repeat(slot, MAX_JOYSTICK)
    {
        if(!joystick_is_gamepad[slot]) continue;
        repeat(i, MAX_JOYSTICK_BUTTON)
        {
            if(joystick_button_pressed[slot][i]) activity = TRUE;
        }
        stick_x = joystick_position_xy[slot][X];
        stick_y = joystick_position_xy[slot][Y];
        if(stick_x > 0.5f || stick_x < -0.5f || stick_y > 0.5f || stick_y < -0.5f) activity = TRUE;
        left_x = stick_x;
        left_y = stick_y;
        // In inventory/equipment panels the D-pad keeps switching panels, only the left stick moves the focus...
        dpad = !gp_ui_inventory_mask;
        if((dpad && joystick_button_down[slot][GP_BTN_DUP]) || stick_y < -0.5f)    held_dir = GP_UP;
        if((dpad && joystick_button_down[slot][GP_BTN_DDOWN]) || stick_y > 0.5f)   held_dir = GP_DOWN;
        if((dpad && joystick_button_down[slot][GP_BTN_DLEFT]) || stick_x < -0.5f)  held_dir = GP_LEFT;
        if((dpad && joystick_button_down[slot][GP_BTN_DRIGHT]) || stick_x > 0.5f)  held_dir = GP_RIGHT;
        if(joystick_button_pressed[slot][GP_BTN_START]) window_key_pressed[SDL_SCANCODE_ESCAPE] = TRUE;  // Start works like the Escape key (set here: input_read() resets the key flags)...
        if(joystick_button_pressed[slot][GP_BTN_A])   a_pressed = TRUE;
        if(joystick_button_unpressed[slot][GP_BTN_A]) a_released = TRUE;
        if(joystick_button_pressed[slot][GP_BTN_B])   b_pressed = TRUE;
        if(joystick_button_pressed[slot][GP_BTN_L3] || joystick_button_pressed[slot][GP_BTN_R3])
        {
            l3_down = TRUE;
        }
        if(joystick_camera_xy[slot][X] != 0.0f || joystick_camera_xy[slot][Y] != 0.0f)
        {
            cursor_x = joystick_camera_xy[slot][X];
            cursor_y = joystick_camera_xy[slot][Y];
            activity = TRUE;
        }
        // Right click = X, except in inventory/equipment panels where X equips into its slot (special 1, like ZL, ZR and Y do for theirs): RB is the right click there...
        rclick = gp_ui_inventory_mask ? GP_BTN_RB : GP_BTN_X;
        if(joystick_button_pressed[slot][rclick])   x_pressed = TRUE;
        if(joystick_button_unpressed[slot][rclick]) x_released = TRUE;
    }


    // The real mouse takes over when it moves, the gamepad takes it back when used...
    if(gp_ui_mouse_moved)
    {
        gp_ui_pad_used = FALSE;
        gp_ui_mouse_moved = FALSE;
    }
    else if(activity)
    {
        gp_ui_pad_used = TRUE;
    }
    // Before a game: always.  During a game: only while a real menu (escape, save, settings...) has widgets...
    cursor_only = gp_ui_cursor_only_seen;
    gp_ui_cursor_only_seen = FALSE;
    gp_ui_active = (gp_ui_pad_used && (!play_game_active || gp_ui_count > 0 || cursor_only));
    if(gp_ui_active && cursor_only)
    {
        // Main menu: cursor only, driven by either stick...
        cursor_x += left_x;
        cursor_y += left_y;
        if(cursor_x > 1.0f) cursor_x = 1.0f;
        if(cursor_x < -1.0f) cursor_x = -1.0f;
        if(cursor_y > 1.0f) cursor_y = 1.0f;
        if(cursor_y < -1.0f) cursor_y = -1.0f;
        held_dir = -1;
        gp_ui_count = 0;
    }


    // Free mouse cursor: in a menu the right stick moves it (left stick / D-pad go back to the focus).
    // Outside menus, L3 or R3 turns the cursor on and off (right stick moves it, A = left click, X = right click)...
    if(l3_down && !gp_ui_active)
    {
        gp_ui_cursor = !gp_ui_cursor;
    }
    if(gp_ui_active)
    {
        gp_ui_cursor = FALSE;
        if(cursor_only)
        {
            gp_ui_free = TRUE;
        }
        else if(held_dir >= 0)
        {
            gp_ui_free = FALSE;
        }
        else if(cursor_x != 0.0f || cursor_y != 0.0f)
        {
            gp_ui_free = TRUE;
        }
    }
    else
    {
        gp_ui_free = FALSE;
    }
    if(gp_ui_cursor || gp_ui_free)
    {
        gp_ui_pad_used = TRUE;
        // Speed in game pixels per second, finer near the center of the stick...
        mouse_x += cursor_x * fabsf(cursor_x) * 120.0f * gp_cursor_speed * dt;
        mouse_y += cursor_y * fabsf(cursor_y) * 120.0f * gp_cursor_speed * dt;
        if(mouse_x < 0.0f) mouse_x = 0.0f;
        if(mouse_y < 0.0f) mouse_y = 0.0f;
        if(mouse_x > virtual_x-1.0f) mouse_x = virtual_x-1.0f;
        if(mouse_y > virtual_y-1.0f) mouse_y = virtual_y-1.0f;
        if(a_pressed)
        {
            mouse_pressed[BUTTON0] = TRUE;
            mouse_down[BUTTON0] = TRUE;
        }
        if(a_released && mouse_down[BUTTON0])
        {
            mouse_unpressed[BUTTON0] = TRUE;
            mouse_down[BUTTON0] = FALSE;
        }
        if(x_pressed)
        {
            mouse_pressed[1] = TRUE;
            mouse_down[1] = TRUE;
        }
        if(x_released && mouse_down[1])
        {
            mouse_unpressed[1] = TRUE;
            mouse_down[1] = FALSE;
        }
        if(gp_ui_free && b_pressed)
        {
            window_key_pressed[SDL_SCANCODE_ESCAPE] = TRUE;
        }
    }
    else if(gp_ui_active && gp_ui_count > 0)
    {
        // Make sure the focus is on something that exists...
        i = gp_ui_find_focus();
        if(i < 0)
        {
            i = gp_ui_find_fallback();
        }
        else
        {
            // Direction pressed (or held and repeating)...
            if(held_dir != gp_ui_dir_last)
            {
                gp_ui_dir_next = 0;
                gp_ui_dir_last = held_dir;
            }
            if(gp_repeat_fire_ms(held_dir >= 0, ticks, &gp_ui_dir_next, 380, 170))
            {
                dir = held_dir;
            }
            typing = (gp_ui_widgets[i].kind == GP_KIND_INPUT && last_input_object == gp_ui_widgets[i].object && last_input_item == gp_ui_widgets[i].item);
            if(dir >= 0 && typing)
            {
                // Typing on the keyboard...  Directions don't leave the text box...
                dir = -1;
            }
            if(dir >= 0 && gp_ui_widgets[i].kind == GP_KIND_SLIDER && (dir == GP_LEFT || dir == GP_RIGHT))
            {
                gp_ui_slider_step = (dir == GP_RIGHT) ? 1 : -1;
                dir = -1;
            }
            if(dir >= 0 && gp_ui_widgets[i].kind == GP_KIND_SLIDER_V && (dir == GP_UP || dir == GP_DOWN))
            {
                gp_ui_slider_step = (dir == GP_DOWN) ? 1 : -1;
                dir = -1;
            }
            if(dir >= 0)
            {
                // Rects are picked from a plain array of GpRect...
                GpRect rects[GP_UI_MAX];
                int n;
                repeat(n, gp_ui_count)
                {
                    rects[n] = gp_ui_widgets[n].rect;
                }
                i = gp_focus_pick(rects, gp_ui_count, i, dir);
            }
        }
        gp_ui_focus_object = gp_ui_widgets[i].object;
        gp_ui_focus_item = gp_ui_widgets[i].item;
        gp_ui_focus_sub = gp_ui_widgets[i].sub;


        // Put the mouse on the widget, and turn A into a left click...
        mouse_x = (gp_ui_widgets[i].rect.x0 + gp_ui_widgets[i].rect.x1) * 0.5f;
        mouse_y = (gp_ui_widgets[i].rect.y0 + gp_ui_widgets[i].rect.y1) * 0.5f;
        gp_ui_last_x = mouse_x;
        gp_ui_last_y = mouse_y;


        // B while carrying an item: put it back where it came from...
        if(gp_ui_dragging && b_pressed)
        {
            repeat(slot, gp_ui_count)
            {
                if(gp_ui_widgets[slot].object == gp_ui_drag_object && gp_ui_widgets[slot].item == gp_ui_drag_item && gp_ui_widgets[slot].sub == gp_ui_drag_sub)
                {
                    mouse_x = (gp_ui_widgets[slot].rect.x0 + gp_ui_widgets[slot].rect.x1) * 0.5f;
                    mouse_y = (gp_ui_widgets[slot].rect.y0 + gp_ui_widgets[slot].rect.y1) * 0.5f;
                    gp_ui_focus_object = gp_ui_drag_object;
                    gp_ui_focus_item = gp_ui_drag_item;
                    gp_ui_focus_sub = gp_ui_drag_sub;
                    gp_ui_last_x = mouse_x;
                    gp_ui_last_y = mouse_y;
                }
            }
            mouse_unpressed[BUTTON0] = TRUE;
            mouse_down[BUTTON0] = FALSE;
            gp_ui_dragging = FALSE;
            b_pressed = FALSE;
        }
        if(a_pressed && gp_ui_widgets[i].kind != GP_KIND_SLIDER && gp_ui_widgets[i].kind != GP_KIND_SLIDER_V)
        {
            if(gp_ui_dragging)
            {
                // Drop the item here...
                mouse_unpressed[BUTTON0] = TRUE;
                mouse_down[BUTTON0] = FALSE;
                gp_ui_dragging = FALSE;
            }
            else
            {
                mouse_pressed[BUTTON0] = TRUE;
                mouse_down[BUTTON0] = TRUE;
                if(gp_ui_widgets[i].kind == GP_KIND_ITEM)
                {
                    // Keep the button held until A is pressed again (or B cancels)...
                    gp_ui_dragging = TRUE;
                    gp_ui_drag_frames = 0;
                    gp_ui_drag_object = gp_ui_widgets[i].object;
                    gp_ui_drag_item = gp_ui_widgets[i].item;
                    gp_ui_drag_sub = gp_ui_widgets[i].sub;
                }
            }
        }
        if(a_released && !gp_ui_dragging && mouse_down[BUTTON0])
        {
            mouse_unpressed[BUTTON0] = TRUE;
            mouse_down[BUTTON0] = FALSE;
        }
        if(x_pressed)
        {
            // Right click: use or equip the item...
            mouse_pressed[1] = TRUE;
        }
        if(b_pressed)
        {
            if(gp_ui_widgets[i].kind == GP_KIND_INPUT && last_input_object == gp_ui_widgets[i].object && last_input_item == gp_ui_widgets[i].item)
            {
                // Done typing...  Same as the Enter key...
                input_write_key_buffer(SDLK_RETURN);
            }
            else if(gp_ui_inventory_mask)
            {
                // Close the inventory/equipment panels...
                gp_ui_close_request = TRUE;
            }
            else
            {
                window_key_pressed[SDL_SCANCODE_ESCAPE] = TRUE;
            }
        }
    }


    // Nothing was picked up (empty slot), or the panel went away: let go of the mouse button...
    if(gp_ui_dragging)
    {
        gp_ui_drag_frames++;
#ifdef DEVTOOL
        log_message("INFO:   gamepad drag frame %d: mouse_down=%d carried=%d mouse_x=%d mouse_y=%d", gp_ui_drag_frames, mouse_down[BUTTON0], gp_ui_item_carried, (int) mouse_x, (int) mouse_y);
#endif
        if(!gp_ui_active || !gp_ui_inventory_mask || (gp_ui_drag_frames > 8 && !gp_ui_item_carried))
        {
            mouse_unpressed[BUTTON0] = TRUE;
            mouse_down[BUTTON0] = FALSE;
            gp_ui_dragging = FALSE;
        }
    }


    // The mouse cursor fades away a few seconds after the gamepad stops using it (a real mouse brings it back)...
    // Only counts while the cursor is actually in use (a menu or the free cursor), not when the stick moves the camera or A attacks...
    shown = l3_down || (gp_ui_active && !prev_active)
            || (gp_ui_active && (gp_ui_focus_object != prev_object || gp_ui_focus_item != prev_item || gp_ui_focus_sub != prev_sub))
            || ((gp_ui_active || gp_ui_cursor) && (dir >= 0 || a_pressed || a_released || b_pressed || x_pressed || x_released || cursor_x != 0.0f || cursor_y != 0.0f));
    prev_active = gp_ui_active;
    prev_object = gp_ui_focus_object;
    prev_item = gp_ui_focus_item;
    prev_sub = gp_ui_focus_sub;
    if(gp_ui_pad_used)
    {
        if(shown)
        {
            mouse_idle_timer = 0;
            last_activity = ticks;
        }
        else if(ticks - last_activity > 3000 && mouse_idle_timer < 1801)
        {
            mouse_idle_timer = 1801;
        }
    }
    gp_ui_holding = (gp_ui_pad_used && mouse_down[BUTTON0]);
    gp_ui_hide_cursor = (gp_ui_active && !gp_ui_free && !gp_ui_cursor && gp_ui_count > 0);
#ifdef DEVTOOL
    {
        // Diagnostics: log whenever the gamepad menu state changes...
        static int last_state = -1;
        int state, focus_kind;
        focus_kind = -1;
        i = gp_ui_find_focus();
        if(i >= 0) focus_kind = gp_ui_widgets[i].kind;
        state = (gp_ui_active) | (gp_ui_free<<1) | (gp_ui_cursor<<2) | (gp_ui_inventory_mask<<3) | (gp_ui_dragging<<7) | (gp_ui_item_carried<<8) | ((focus_kind+1)<<9);
        if(state != last_state)
        {
            last_state = state;
            log_message("INFO:   gamepad ui: active=%d free=%d cursor=%d inv_mask=%d dragging=%d carried=%d focus_kind=%d widgets=%d", gp_ui_active, gp_ui_free, gp_ui_cursor, gp_ui_inventory_mask, gp_ui_dragging, gp_ui_item_carried, focus_kind, gp_ui_count);
        }
    }
#endif
    gp_ui_count = 0;
}
