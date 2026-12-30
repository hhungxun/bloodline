#define _POSIX_C_SOURCE 200809L

#include "bridge.h"

#include <assert.h>
#include <linux/input-event-codes.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <wayland-server-core.h>
#include <wlr/backend.h>
#include <wlr/render/allocator.h>
#include <wlr/render/wlr_renderer.h>
#include <wlr/types/wlr_compositor.h>
#include <wlr/types/wlr_cursor.h>
#include <wlr/types/wlr_data_device.h>
#include <wlr/types/wlr_input_device.h>
#include <wlr/types/wlr_keyboard.h>
#include <wlr/types/wlr_output.h>
#include <wlr/types/wlr_output_layout.h>
#include <wlr/types/wlr_pointer.h>
#include <wlr/types/wlr_scene.h>
#include <wlr/types/wlr_seat.h>
#include <wlr/types/wlr_subcompositor.h>
#include <wlr/types/wlr_xcursor_manager.h>
#include <wlr/types/wlr_xdg_shell.h>
#include <wlr/util/log.h>
#include <xkbcommon/xkbcommon.h>

#define BLOODWM_EVENT_QUEUE_CAP 256

enum {
    EV_NONE = 0,
    EV_OUTPUT_ADDED = 1,
    EV_OUTPUT_REMOVED = 2,
    EV_WINDOW_MAPPED = 3,
    EV_WINDOW_UNMAPPED = 4,
    EV_KEY_ACTION = 5,
    EV_POINTER_MOTION = 6,
    EV_POINTER_BUTTON = 7,
    EV_QUIT_REQUESTED = 8,
};

struct bloodwm_output {
    struct wl_list link;
    struct bloodwm_backend *backend;
    struct wlr_output *wlr_output;
    uint64_t id;
    struct wl_listener frame;
    struct wl_listener request_state;
    struct wl_listener destroy;
};

struct bloodwm_toplevel {
    struct wl_list link;
    struct bloodwm_backend *backend;
    struct wlr_xdg_toplevel *xdg_toplevel;
    struct wlr_scene_tree *scene_tree;
    uint64_t id;
    bool mapped;
    int32_t last_w;
    int32_t last_h;
    struct wl_listener map;
    struct wl_listener unmap;
    struct wl_listener commit;
    struct wl_listener destroy;
    struct wl_listener request_move;
    struct wl_listener request_resize;
    struct wl_listener request_fullscreen;
};

struct bloodwm_popup {
    struct wlr_xdg_popup *xdg_popup;
    struct wl_listener commit;
    struct wl_listener destroy;
};

struct bloodwm_keyboard {
    struct wl_list link;
    struct bloodwm_backend *backend;
    struct wlr_keyboard *wlr_keyboard;
    struct wl_listener modifiers;
    struct wl_listener key;
    struct wl_listener destroy;
};

struct bloodwm_backend {
    struct wl_display *display;
    struct wl_event_loop *event_loop;
    struct wlr_backend *wlr_backend;
    struct wlr_renderer *renderer;
    struct wlr_allocator *allocator;
    struct wlr_scene *scene;
    struct wlr_scene_output_layout *scene_layout;

    // Ordered z-layers matching bloodwm.types.ZLayer
    struct wlr_scene_tree *layer_tiled;
    struct wlr_scene_tree *layer_floating;
    struct wlr_scene_tree *layer_fullscreen;

    struct wlr_xdg_shell *xdg_shell;
    struct wl_listener new_xdg_toplevel;
    struct wl_listener new_xdg_popup;
    struct wl_list toplevels;

    struct wlr_cursor *cursor;
    struct wlr_xcursor_manager *cursor_mgr;
    struct wl_listener cursor_motion;
    struct wl_listener cursor_motion_absolute;
    struct wl_listener cursor_button;
    struct wl_listener cursor_axis;
    struct wl_listener cursor_frame;

    struct wlr_seat *seat;
    struct wl_listener new_input;
    struct wl_listener request_cursor;
    struct wl_listener request_set_selection;
    struct wl_list keyboards;

    struct wlr_output_layout *output_layout;
    struct wl_list outputs;
    struct wl_listener new_output;

    const char *socket;
    uint64_t next_output_id;
    uint64_t next_window_id;
    uint64_t focused_window_id;
    uint32_t mod_mask;
    bool should_quit;

    // Ring buffer of events delivered to Blood
    bloodwm_event_t ev_queue[BLOODWM_EVENT_QUEUE_CAP];
    size_t ev_head;
    size_t ev_tail;
    size_t ev_count;
};

static void push_event(struct bloodwm_backend *b, bloodwm_event_t ev) {
    if (b->ev_count >= BLOODWM_EVENT_QUEUE_CAP) {
        // Drop oldest event to keep queue responsive under heavy pointer motion
        b->ev_head = (b->ev_head + 1) % BLOODWM_EVENT_QUEUE_CAP;
        b->ev_count--;
    }
    b->ev_queue[b->ev_tail] = ev;
    b->ev_tail = (b->ev_tail + 1) % BLOODWM_EVENT_QUEUE_CAP;
    b->ev_count++;
}

static bool pop_event(struct bloodwm_backend *b, bloodwm_event_t *out) {
    if (b->ev_count == 0) {
        return false;
    }
    *out = b->ev_queue[b->ev_head];
    b->ev_head = (b->ev_head + 1) % BLOODWM_EVENT_QUEUE_CAP;
    b->ev_count--;
    return true;
}

static struct bloodwm_toplevel *find_toplevel(struct bloodwm_backend *b, uint64_t id) {
    struct bloodwm_toplevel *t;
    wl_list_for_each(t, &b->toplevels, link) {
        if (t->id == id) {
            return t;
        }
    }
    return NULL;
}

static struct bloodwm_toplevel *toplevel_at(
    struct bloodwm_backend *b,
    double lx,
    double ly,
    struct wlr_surface **surface,
    double *sx,
    double *sy
) {
    struct wlr_scene_node *node = wlr_scene_node_at(&b->scene->tree.node, lx, ly, sx, sy);
    if (!node || node->type != WLR_SCENE_NODE_BUFFER) {
        return NULL;
    }
    struct wlr_scene_buffer *scene_buffer = wlr_scene_buffer_from_node(node);
    struct wlr_scene_surface *scene_surface = wlr_scene_surface_try_from_buffer(scene_buffer);
    if (!scene_surface) {
        return NULL;
    }
    *surface = scene_surface->surface;

    struct wlr_scene_tree *tree = node->parent;
    while (tree && !tree->node.data) {
        tree = tree->node.parent;
    }
    return tree ? (struct bloodwm_toplevel *)tree->node.data : NULL;
}

/* ==================== Output handling ==================== */

static void output_frame(struct wl_listener *listener, void *data) {
    (void)data;
    struct bloodwm_output *output = wl_container_of(listener, output, frame);
    struct wlr_scene *scene = output->backend->scene;
    struct wlr_scene_output *scene_output = wlr_scene_get_scene_output(scene, output->wlr_output);
    if (!scene_output) {
        return;
    }
    wlr_scene_output_commit(scene_output, NULL);

    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    wlr_scene_output_send_frame_done(scene_output, &now);
}

static void output_request_state(struct wl_listener *listener, void *data) {
    struct bloodwm_output *output = wl_container_of(listener, output, request_state);
    const struct wlr_output_event_request_state *event = data;
    wlr_output_commit_state(output->wlr_output, event->state);

    struct wlr_box box;
    wlr_output_layout_get_box(output->backend->output_layout, output->wlr_output, &box);
    bloodwm_event_t ev = {
        .kind = EV_OUTPUT_ADDED,
        .id = output->id,
        .a = box.x,
        .b = box.y,
        .c = box.width,
        .d = box.height,
    };
    push_event(output->backend, ev);
}

static void output_destroy(struct wl_listener *listener, void *data) {
    (void)data;
    struct bloodwm_output *output = wl_container_of(listener, output, destroy);
    bloodwm_event_t ev = { .kind = EV_OUTPUT_REMOVED, .id = output->id };
    push_event(output->backend, ev);

    wl_list_remove(&output->frame.link);
    wl_list_remove(&output->request_state.link);
    wl_list_remove(&output->destroy.link);
    wl_list_remove(&output->link);
    free(output);
}

static void server_new_output(struct wl_listener *listener, void *data) {
    struct bloodwm_backend *b = wl_container_of(listener, b, new_output);
    struct wlr_output *wlr_output = data;

    wlr_output_init_render(wlr_output, b->allocator, b->renderer);

    struct wlr_output_state state;
    wlr_output_state_init(&state);
    wlr_output_state_set_enabled(&state, true);

    struct wlr_output_mode *mode = wlr_output_preferred_mode(wlr_output);
    if (mode) {
        wlr_output_state_set_mode(&state, mode);
    }
    wlr_output_commit_state(wlr_output, &state);
    wlr_output_state_finish(&state);

    struct bloodwm_output *output = calloc(1, sizeof(*output));
    output->backend = b;
    output->wlr_output = wlr_output;
    output->id = b->next_output_id++;

    output->frame.notify = output_frame;
    wl_signal_add(&wlr_output->events.frame, &output->frame);
    output->request_state.notify = output_request_state;
    wl_signal_add(&wlr_output->events.request_state, &output->request_state);
    output->destroy.notify = output_destroy;
    wl_signal_add(&wlr_output->events.destroy, &output->destroy);

    wl_list_insert(&b->outputs, &output->link);

    struct wlr_output_layout_output *l_output = wlr_output_layout_add_auto(b->output_layout, wlr_output);
    struct wlr_scene_output *scene_output = wlr_scene_output_create(b->scene, wlr_output);
    wlr_scene_output_layout_add_output(b->scene_layout, l_output, scene_output);

    struct wlr_box box;
    wlr_output_layout_get_box(b->output_layout, wlr_output, &box);
    bloodwm_event_t ev = {
        .kind = EV_OUTPUT_ADDED,
        .id = output->id,
        .a = box.x,
        .b = box.y,
        .c = box.width > 0 ? box.width : 1280,
        .d = box.height > 0 ? box.height : 720,
    };
    push_event(b, ev);
}

/* ==================== XDG Shell handling ==================== */

static void xdg_toplevel_map(struct wl_listener *listener, void *data) {
    (void)data;
    struct bloodwm_toplevel *t = wl_container_of(listener, t, map);
    t->mapped = true;

    int32_t floating_hint = (t->xdg_toplevel->parent != NULL) ? 1 : 0;
    bloodwm_event_t ev = {
        .kind = EV_WINDOW_MAPPED,
        .id = t->id,
        .a = floating_hint,
    };
    push_event(t->backend, ev);
}

static void xdg_toplevel_unmap(struct wl_listener *listener, void *data) {
    (void)data;
    struct bloodwm_toplevel *t = wl_container_of(listener, t, unmap);
    t->mapped = false;
    if (t->backend->focused_window_id == t->id) {
        t->backend->focused_window_id = 0;
    }
    bloodwm_event_t ev = {
        .kind = EV_WINDOW_UNMAPPED,
        .id = t->id,
    };
    push_event(t->backend, ev);
}

static void xdg_toplevel_commit(struct wl_listener *listener, void *data) {
    (void)data;
    struct bloodwm_toplevel *t = wl_container_of(listener, t, commit);
    if (t->xdg_toplevel->base->initial_commit) {
        wlr_xdg_toplevel_set_size(t->xdg_toplevel, 0, 0);
    }
}

static void xdg_toplevel_destroy(struct wl_listener *listener, void *data) {
    (void)data;
    struct bloodwm_toplevel *t = wl_container_of(listener, t, destroy);
    wl_list_remove(&t->map.link);
    wl_list_remove(&t->unmap.link);
    wl_list_remove(&t->commit.link);
    wl_list_remove(&t->destroy.link);
    wl_list_remove(&t->request_move.link);
    wl_list_remove(&t->request_resize.link);
    wl_list_remove(&t->request_fullscreen.link);
    wl_list_remove(&t->link);
    free(t);
}

static void xdg_toplevel_request_move(struct wl_listener *listener, void *data) {
    (void)listener;
    (void)data;
}

static void xdg_toplevel_request_resize(struct wl_listener *listener, void *data) {
    (void)listener;
    (void)data;
}

static void xdg_toplevel_request_fullscreen(struct wl_listener *listener, void *data) {
    (void)data;
    struct bloodwm_toplevel *t = wl_container_of(listener, t, request_fullscreen);
    if (t->xdg_toplevel->base->initialized) {
        wlr_xdg_surface_schedule_configure(t->xdg_toplevel->base);
    }
}

static void server_new_xdg_toplevel(struct wl_listener *listener, void *data) {
    struct bloodwm_backend *b = wl_container_of(listener, b, new_xdg_toplevel);
    struct wlr_xdg_toplevel *xdg_toplevel = data;

    struct bloodwm_toplevel *t = calloc(1, sizeof(*t));
    t->backend = b;
    t->xdg_toplevel = xdg_toplevel;
    t->id = b->next_window_id++;
    t->scene_tree = wlr_scene_xdg_surface_create(b->layer_tiled, xdg_toplevel->base);
    t->scene_tree->node.data = t;
    xdg_toplevel->base->data = t->scene_tree;

    t->map.notify = xdg_toplevel_map;
    wl_signal_add(&xdg_toplevel->base->surface->events.map, &t->map);
    t->unmap.notify = xdg_toplevel_unmap;
    wl_signal_add(&xdg_toplevel->base->surface->events.unmap, &t->unmap);
    t->commit.notify = xdg_toplevel_commit;
    wl_signal_add(&xdg_toplevel->base->surface->events.commit, &t->commit);
    t->destroy.notify = xdg_toplevel_destroy;
    wl_signal_add(&xdg_toplevel->events.destroy, &t->destroy);

    t->request_move.notify = xdg_toplevel_request_move;
    wl_signal_add(&xdg_toplevel->events.request_move, &t->request_move);
    t->request_resize.notify = xdg_toplevel_request_resize;
    wl_signal_add(&xdg_toplevel->events.request_resize, &t->request_resize);
    t->request_fullscreen.notify = xdg_toplevel_request_fullscreen;
    wl_signal_add(&xdg_toplevel->events.request_fullscreen, &t->request_fullscreen);

    wl_list_insert(&b->toplevels, &t->link);
}

static void xdg_popup_commit(struct wl_listener *listener, void *data) {
    (void)data;
    struct bloodwm_popup *p = wl_container_of(listener, p, commit);
    if (p->xdg_popup->base->initial_commit) {
        wlr_xdg_surface_schedule_configure(p->xdg_popup->base);
    }
}

static void xdg_popup_destroy(struct wl_listener *listener, void *data) {
    (void)data;
    struct bloodwm_popup *p = wl_container_of(listener, p, destroy);
    wl_list_remove(&p->commit.link);
    wl_list_remove(&p->destroy.link);
    free(p);
}

static void server_new_xdg_popup(struct wl_listener *listener, void *data) {
    (void)listener;
    struct wlr_xdg_popup *xdg_popup = data;

    struct bloodwm_popup *p = calloc(1, sizeof(*p));
    p->xdg_popup = xdg_popup;

    struct wlr_xdg_surface *parent = wlr_xdg_surface_try_from_wlr_surface(xdg_popup->parent);
    if (parent && parent->data) {
        struct wlr_scene_tree *parent_tree = parent->data;
        xdg_popup->base->data = wlr_scene_xdg_surface_create(parent_tree, xdg_popup->base);
    }

    p->commit.notify = xdg_popup_commit;
    wl_signal_add(&xdg_popup->base->surface->events.commit, &p->commit);
    p->destroy.notify = xdg_popup_destroy;
    wl_signal_add(&xdg_popup->events.destroy, &p->destroy);
}

/* ==================== Keyboard & Pointer handling ==================== */

static bool handle_keybinding(struct bloodwm_backend *b, uint32_t mods, xkb_keysym_t sym) {
    bool shift = (mods & WLR_MODIFIER_SHIFT) != 0;
    int32_t code = 0;
    int32_t arg = 0;

    if (sym == XKB_KEY_Return) {
        code = 12; // SpawnTerminal
    } else if (sym == XKB_KEY_q || sym == XKB_KEY_Q) {
        code = 8; // CloseFocused
    } else if (sym == XKB_KEY_j || sym == XKB_KEY_Tab) {
        code = 1; // FocusNext
    } else if (sym == XKB_KEY_k) {
        code = 2; // FocusPrev
    } else if (sym == XKB_KEY_space) {
        code = 3; // ToggleFloating
    } else if (sym == XKB_KEY_f || sym == XKB_KEY_F) {
        code = 4; // ToggleFullscreen
    } else if (sym == XKB_KEY_m || sym == XKB_KEY_M) {
        code = 5; // PromoteMaster
    } else if (sym == XKB_KEY_l) {
        code = 6; // GrowMaster
    } else if (sym == XKB_KEY_h) {
        code = 7; // ShrinkMaster
    } else if (sym == XKB_KEY_o || sym == XKB_KEY_O) {
        code = 11; // FocusMonitorNext
    } else if (sym == XKB_KEY_Escape || (shift && (sym == XKB_KEY_E || sym == XKB_KEY_e))) {
        code = 13; // Quit
    } else if (sym >= XKB_KEY_1 && sym <= XKB_KEY_9) {
        code = shift ? 10 : 9;
        arg = (int32_t)(sym - XKB_KEY_1 + 1);
    } else {
        // Handle shifted number symbols (!@#$%^&*() for MoveFocusedToWorkspace)
        switch (sym) {
            case XKB_KEY_exclam:      code = 10; arg = 1; break;
            case XKB_KEY_at:          code = 10; arg = 2; break;
            case XKB_KEY_numbersign:  code = 10; arg = 3; break;
            case XKB_KEY_dollar:      code = 10; arg = 4; break;
            case XKB_KEY_percent:     code = 10; arg = 5; break;
            case XKB_KEY_asciicircum: code = 10; arg = 6; break;
            case XKB_KEY_ampersand:   code = 10; arg = 7; break;
            case XKB_KEY_asterisk:    code = 10; arg = 8; break;
            case XKB_KEY_parenleft:   code = 10; arg = 9; break;
            default: break;
        }
    }

    if (code == 0) {
        return false;
    }

    bloodwm_event_t ev = {
        .kind = EV_KEY_ACTION,
        .id = 0,
        .a = code,
        .b = arg,
    };
    push_event(b, ev);
    return true;
}

static void keyboard_handle_modifiers(struct wl_listener *listener, void *data) {
    (void)data;
    struct bloodwm_keyboard *kb = wl_container_of(listener, kb, modifiers);
    wlr_seat_set_keyboard(kb->backend->seat, kb->wlr_keyboard);
    wlr_seat_keyboard_notify_modifiers(kb->backend->seat, &kb->wlr_keyboard->modifiers);
}

static void keyboard_handle_key(struct wl_listener *listener, void *data) {
    struct bloodwm_keyboard *kb = wl_container_of(listener, kb, key);
    struct bloodwm_backend *b = kb->backend;
    struct wlr_keyboard_key_event *event = data;

    uint32_t keycode = event->keycode + 8;
    const xkb_keysym_t *syms;
    int nsyms = xkb_state_key_get_syms(kb->wlr_keyboard->xkb_state, keycode, &syms);

    bool handled = false;
    uint32_t mods = wlr_keyboard_get_modifiers(kb->wlr_keyboard);
    if ((mods & b->mod_mask) && event->state == WL_KEYBOARD_KEY_STATE_PRESSED) {
        for (int i = 0; i < nsyms; i++) {
            handled = handle_keybinding(b, mods, syms[i]);
            if (handled) {
                break;
            }
        }
    }

    if (!handled) {
        wlr_seat_set_keyboard(b->seat, kb->wlr_keyboard);
        wlr_seat_keyboard_notify_key(b->seat, event->time_msec, event->keycode, event->state);
    }
}

static void keyboard_handle_destroy(struct wl_listener *listener, void *data) {
    (void)data;
    struct bloodwm_keyboard *kb = wl_container_of(listener, kb, destroy);
    wl_list_remove(&kb->modifiers.link);
    wl_list_remove(&kb->key.link);
    wl_list_remove(&kb->destroy.link);
    wl_list_remove(&kb->link);
    free(kb);
}

static void server_new_keyboard(struct bloodwm_backend *b, struct wlr_input_device *device) {
    struct wlr_keyboard *wlr_keyboard = wlr_keyboard_from_input_device(device);

    struct bloodwm_keyboard *kb = calloc(1, sizeof(*kb));
    kb->backend = b;
    kb->wlr_keyboard = wlr_keyboard;

    struct xkb_context *context = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    struct xkb_keymap *keymap = xkb_keymap_new_from_names(context, NULL, XKB_KEYMAP_COMPILE_NO_FLAGS);
    wlr_keyboard_set_keymap(wlr_keyboard, keymap);
    xkb_keymap_unref(keymap);
    xkb_context_unref(context);
    wlr_keyboard_set_repeat_info(wlr_keyboard, 25, 600);

    kb->modifiers.notify = keyboard_handle_modifiers;
    wl_signal_add(&wlr_keyboard->events.modifiers, &kb->modifiers);
    kb->key.notify = keyboard_handle_key;
    wl_signal_add(&wlr_keyboard->events.key, &kb->key);
    kb->destroy.notify = keyboard_handle_destroy;
    wl_signal_add(&device->events.destroy, &kb->destroy);

    wlr_seat_set_keyboard(b->seat, wlr_keyboard);
    wl_list_insert(&b->keyboards, &kb->link);
}

static void process_cursor_motion(struct bloodwm_backend *b, uint32_t time) {
    bloodwm_event_t ev = {
        .kind = EV_POINTER_MOTION,
        .a = (int32_t)b->cursor->x,
        .b = (int32_t)b->cursor->y,
    };
    push_event(b, ev);

    double sx = 0, sy = 0;
    struct wlr_surface *surface = NULL;
    struct bloodwm_toplevel *t = toplevel_at(b, b->cursor->x, b->cursor->y, &surface, &sx, &sy);
    if (!t) {
        wlr_cursor_set_xcursor(b->cursor, b->cursor_mgr, "default");
    }
    if (surface) {
        wlr_seat_pointer_notify_enter(b->seat, surface, sx, sy);
        wlr_seat_pointer_notify_motion(b->seat, time, sx, sy);
    } else {
        wlr_seat_pointer_clear_focus(b->seat);
    }
}

static void server_cursor_motion(struct wl_listener *listener, void *data) {
    struct bloodwm_backend *b = wl_container_of(listener, b, cursor_motion);
    struct wlr_pointer_motion_event *event = data;
    wlr_cursor_move(b->cursor, &event->pointer->base, event->delta_x, event->delta_y);
    process_cursor_motion(b, event->time_msec);
}

static void server_cursor_motion_absolute(struct wl_listener *listener, void *data) {
    struct bloodwm_backend *b = wl_container_of(listener, b, cursor_motion_absolute);
    struct wlr_pointer_motion_absolute_event *event = data;
    wlr_cursor_warp_absolute(b->cursor, &event->pointer->base, event->x, event->y);
    process_cursor_motion(b, event->time_msec);
}

static void server_cursor_button(struct wl_listener *listener, void *data) {
    struct bloodwm_backend *b = wl_container_of(listener, b, cursor_button);
    struct wlr_pointer_button_event *event = data;

    struct wlr_keyboard *kb = wlr_seat_get_keyboard(b->seat);
    uint32_t mods = kb ? wlr_keyboard_get_modifiers(kb) : 0;
    bool mod_held = (mods & b->mod_mask) != 0;

    int32_t btn = 0;
    if (event->button == BTN_LEFT) {
        btn = 1;
    } else if (event->button == BTN_RIGHT) {
        btn = 2;
    }

    if (btn != 0) {
        bloodwm_event_t ev = {
            .kind = EV_POINTER_BUTTON,
            .a = btn,
            .b = (event->state == WL_POINTER_BUTTON_STATE_PRESSED) ? 1 : 0,
            .c = mod_held ? 1 : 0,
        };
        push_event(b, ev);
    }

    if (!mod_held) {
        wlr_seat_pointer_notify_button(b->seat, event->time_msec, event->button, event->state);
    }
}

static void server_cursor_axis(struct wl_listener *listener, void *data) {
    struct bloodwm_backend *b = wl_container_of(listener, b, cursor_axis);
    struct wlr_pointer_axis_event *event = data;
    wlr_seat_pointer_notify_axis(
        b->seat, event->time_msec, event->orientation,
        event->delta, event->delta_discrete, event->source, event->relative_direction
    );
}

static void server_cursor_frame(struct wl_listener *listener, void *data) {
    (void)data;
    struct bloodwm_backend *b = wl_container_of(listener, b, cursor_frame);
    wlr_seat_pointer_notify_frame(b->seat);
}

static void server_new_input(struct wl_listener *listener, void *data) {
    struct bloodwm_backend *b = wl_container_of(listener, b, new_input);
    struct wlr_input_device *device = data;
    switch (device->type) {
        case WLR_INPUT_DEVICE_KEYBOARD:
            server_new_keyboard(b, device);
            break;
        case WLR_INPUT_DEVICE_POINTER:
            wlr_cursor_attach_input_device(b->cursor, device);
            break;
        default:
            break;
    }
    uint32_t caps = WL_SEAT_CAPABILITY_POINTER;
    if (!wl_list_empty(&b->keyboards)) {
        caps |= WL_SEAT_CAPABILITY_KEYBOARD;
    }
    wlr_seat_set_capabilities(b->seat, caps);
}

static void seat_request_cursor(struct wl_listener *listener, void *data) {
    struct bloodwm_backend *b = wl_container_of(listener, b, request_cursor);
    struct wlr_seat_pointer_request_set_cursor_event *event = data;
    if (b->seat->pointer_state.focused_client == event->seat_client) {
        wlr_cursor_set_surface(b->cursor, event->surface, event->hotspot_x, event->hotspot_y);
    }
}

static void seat_request_set_selection(struct wl_listener *listener, void *data) {
    struct bloodwm_backend *b = wl_container_of(listener, b, request_set_selection);
    struct wlr_seat_request_set_selection_event *event = data;
    wlr_seat_set_selection(b->seat, event->source, event->serial);
}

/* ==================== Public C FFI API ==================== */

bloodwm_backend_t *bloodwm_backend_create(void) {
    wlr_log_init(WLR_INFO, NULL);

    struct bloodwm_backend *b = calloc(1, sizeof(*b));
    if (!b) {
        return NULL;
    }
    b->next_output_id = 1;
    b->next_window_id = 1;

    // Default to Alt when nested inside another Wayland/X11 session so it doesn't clash with host Super.
    const char *mod_env = getenv("BLOODWM_MOD");
    if (mod_env && strcmp(mod_env, "alt") == 0) {
        b->mod_mask = WLR_MODIFIER_ALT;
    } else if (mod_env && strcmp(mod_env, "super") == 0) {
        b->mod_mask = WLR_MODIFIER_LOGO;
    } else if (getenv("WAYLAND_DISPLAY") || getenv("DISPLAY")) {
        b->mod_mask = WLR_MODIFIER_ALT;
    } else {
        b->mod_mask = WLR_MODIFIER_LOGO;
    }

    b->display = wl_display_create();
    if (!b->display) {
        free(b);
        return NULL;
    }
    b->event_loop = wl_display_get_event_loop(b->display);

    b->wlr_backend = wlr_backend_autocreate(b->event_loop, NULL);
    if (!b->wlr_backend) {
        fprintf(stderr, "bloodwm: failed to create wlr_backend\n");
        wl_display_destroy(b->display);
        free(b);
        return NULL;
    }

    b->renderer = wlr_renderer_autocreate(b->wlr_backend);
    if (!b->renderer) {
        fprintf(stderr, "bloodwm: failed to create wlr_renderer\n");
        wl_display_destroy(b->display);
        free(b);
        return NULL;
    }
    wlr_renderer_init_wl_display(b->renderer, b->display);

    b->allocator = wlr_allocator_autocreate(b->wlr_backend, b->renderer);
    if (!b->allocator) {
        fprintf(stderr, "bloodwm: failed to create wlr_allocator\n");
        wl_display_destroy(b->display);
        free(b);
        return NULL;
    }

    wlr_compositor_create(b->display, 5, b->renderer);
    wlr_subcompositor_create(b->display);
    wlr_data_device_manager_create(b->display);

    b->output_layout = wlr_output_layout_create(b->display);
    wl_list_init(&b->outputs);
    b->new_output.notify = server_new_output;
    wl_signal_add(&b->wlr_backend->events.new_output, &b->new_output);

    b->scene = wlr_scene_create();
    b->scene_layout = wlr_scene_attach_output_layout(b->scene, b->output_layout);
    b->layer_tiled = wlr_scene_tree_create(&b->scene->tree);
    b->layer_floating = wlr_scene_tree_create(&b->scene->tree);
    b->layer_fullscreen = wlr_scene_tree_create(&b->scene->tree);

    wl_list_init(&b->toplevels);
    b->xdg_shell = wlr_xdg_shell_create(b->display, 3);
    b->new_xdg_toplevel.notify = server_new_xdg_toplevel;
    wl_signal_add(&b->xdg_shell->events.new_toplevel, &b->new_xdg_toplevel);
    b->new_xdg_popup.notify = server_new_xdg_popup;
    wl_signal_add(&b->xdg_shell->events.new_popup, &b->new_xdg_popup);

    b->cursor = wlr_cursor_create();
    wlr_cursor_attach_output_layout(b->cursor, b->output_layout);
    b->cursor_mgr = wlr_xcursor_manager_create(NULL, 24);

    b->cursor_motion.notify = server_cursor_motion;
    wl_signal_add(&b->cursor->events.motion, &b->cursor_motion);
    b->cursor_motion_absolute.notify = server_cursor_motion_absolute;
    wl_signal_add(&b->cursor->events.motion_absolute, &b->cursor_motion_absolute);
    b->cursor_button.notify = server_cursor_button;
    wl_signal_add(&b->cursor->events.button, &b->cursor_button);
    b->cursor_axis.notify = server_cursor_axis;
    wl_signal_add(&b->cursor->events.axis, &b->cursor_axis);
    b->cursor_frame.notify = server_cursor_frame;
    wl_signal_add(&b->cursor->events.frame, &b->cursor_frame);

    wl_list_init(&b->keyboards);
    b->new_input.notify = server_new_input;
    wl_signal_add(&b->wlr_backend->events.new_input, &b->new_input);
    b->seat = wlr_seat_create(b->display, "seat0");
    b->request_cursor.notify = seat_request_cursor;
    wl_signal_add(&b->seat->events.request_set_cursor, &b->request_cursor);
    b->request_set_selection.notify = seat_request_set_selection;
    wl_signal_add(&b->seat->events.request_set_selection, &b->request_set_selection);

    b->socket = wl_display_add_socket_auto(b->display);
    if (!b->socket) {
        fprintf(stderr, "bloodwm: failed to add Wayland socket\n");
        wlr_backend_destroy(b->wlr_backend);
        wl_display_destroy(b->display);
        free(b);
        return NULL;
    }

    if (!wlr_backend_start(b->wlr_backend)) {
        fprintf(stderr, "bloodwm: failed to start wlr_backend\n");
        wlr_backend_destroy(b->wlr_backend);
        wl_display_destroy(b->display);
        free(b);
        return NULL;
    }

    setenv("WAYLAND_DISPLAY", b->socket, true);
    fprintf(stderr, "bloodwm: listening on WAYLAND_DISPLAY=%s (mod=%s)\n",
        b->socket, (b->mod_mask == WLR_MODIFIER_ALT) ? "Alt" : "Super");
    return b;
}

int32_t bloodwm_backend_poll_event(bloodwm_backend_t *backend, bloodwm_event_t *out_event, int32_t timeout_ms) {
    if (!backend || !out_event || backend->should_quit) {
        return -1;
    }
    if (pop_event(backend, out_event)) {
        return 1;
    }

    wl_display_flush_clients(backend->display);
    int rc = wl_event_loop_dispatch(backend->event_loop, timeout_ms);
    if (rc < 0) {
        return -1;
    }
    if (pop_event(backend, out_event)) {
        return 1;
    }
    return 0;
}

int32_t bloodwm_backend_apply_placements(
    bloodwm_backend_t *backend,
    const bloodwm_placement_t *placements,
    size_t count
) {
    if (!backend) {
        return -1;
    }

    // Hide all mapped toplevels first; visible placements below will re-enable them.
    struct bloodwm_toplevel *t;
    wl_list_for_each(t, &backend->toplevels, link) {
        wlr_scene_node_set_enabled(&t->scene_tree->node, false);
        wlr_xdg_toplevel_set_activated(t->xdg_toplevel, false);
    }

    uint64_t new_focused = 0;

    for (size_t i = 0; i < count; i++) {
        const bloodwm_placement_t *p = &placements[i];
        struct bloodwm_toplevel *win = find_toplevel(backend, p->window_id);
        if (!win || !win->mapped) {
            continue;
        }

        struct wlr_scene_tree *target_layer = backend->layer_tiled;
        if (p->layer == 1) {
            target_layer = backend->layer_floating;
        } else if (p->layer >= 2) {
            target_layer = backend->layer_fullscreen;
        }

        wlr_scene_node_reparent(&win->scene_tree->node, target_layer);
        wlr_scene_node_set_enabled(&win->scene_tree->node, true);
        wlr_scene_node_set_position(&win->scene_tree->node, p->rect.x, p->rect.y);

        int32_t w = (int32_t)p->rect.width;
        int32_t h = (int32_t)p->rect.height;
        if (w != win->last_w || h != win->last_h) {
            wlr_xdg_toplevel_set_size(win->xdg_toplevel, w, h);
            win->last_w = w;
            win->last_h = h;
        }

        if (p->focused) {
            new_focused = win->id;
            wlr_scene_node_raise_to_top(&win->scene_tree->node);
            wlr_xdg_toplevel_set_activated(win->xdg_toplevel, true);
            struct wlr_keyboard *kb = wlr_seat_get_keyboard(backend->seat);
            if (kb) {
                wlr_seat_keyboard_notify_enter(
                    backend->seat,
                    win->xdg_toplevel->base->surface,
                    kb->keycodes,
                    kb->num_keycodes,
                    &kb->modifiers
                );
            }
        }
    }

    if (new_focused == 0 && backend->focused_window_id != 0) {
        wlr_seat_keyboard_clear_focus(backend->seat);
    }
    backend->focused_window_id = new_focused;
    return 0;
}

int32_t bloodwm_backend_close_window(bloodwm_backend_t *backend, uint64_t window_id) {
    if (!backend) {
        return -1;
    }
    struct bloodwm_toplevel *win = find_toplevel(backend, window_id);
    if (!win) {
        return 0;
    }
    wlr_xdg_toplevel_send_close(win->xdg_toplevel);
    return 0;
}

int32_t bloodwm_backend_spawn_terminal(void) {
    pid_t pid = fork();
    if (pid == 0) {
        const char *terms[] = { "foot", "alacritty", "kitty", "ptyxis", "gnome-terminal", "weston-terminal", "xterm", NULL };
        for (int i = 0; terms[i]; i++) {
            execlp(terms[i], terms[i], (char *)NULL);
        }
        _exit(127);
    }
    return pid > 0 ? 0 : -1;
}

void bloodwm_backend_destroy(bloodwm_backend_t *backend) {
    if (!backend) {
        return;
    }
    wl_display_destroy_clients(backend->display);
    wlr_scene_node_destroy(&backend->scene->tree.node);
    wlr_xcursor_manager_destroy(backend->cursor_mgr);
    wlr_cursor_destroy(backend->cursor);
    wlr_allocator_destroy(backend->allocator);
    wlr_renderer_destroy(backend->renderer);
    wlr_backend_destroy(backend->wlr_backend);
    wl_display_destroy(backend->display);
    free(backend);
}
