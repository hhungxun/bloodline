#define _GNU_SOURCE
#define _POSIX_C_SOURCE 200809L

#include "bridge.h"

#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input-event-codes.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include <wayland-server-core.h>
#include <wlr/backend.h>
#include <wlr/render/allocator.h>
#include <wlr/render/wlr_renderer.h>
#include <wlr/types/wlr_alpha_modifier_v1.h>
#include <wlr/types/wlr_compositor.h>
#include <wlr/types/wlr_cursor.h>
#include <wlr/types/wlr_cursor_shape_v1.h>
#include <wlr/types/wlr_data_device.h>
#include <wlr/types/wlr_export_dmabuf_v1.h>
#include <wlr/types/wlr_ext_foreign_toplevel_list_v1.h>
#include <wlr/types/wlr_ext_image_capture_source_v1.h>
#include <wlr/types/wlr_ext_image_copy_capture_v1.h>
#include <wlr/types/wlr_foreign_toplevel_management_v1.h>
#include <wlr/types/wlr_fractional_scale_v1.h>
#include <wlr/types/wlr_gamma_control_v1.h>
#include <wlr/types/wlr_idle_inhibit_v1.h>
#include <wlr/types/wlr_idle_notify_v1.h>
#include <wlr/types/wlr_input_device.h>
#include <wlr/types/wlr_keyboard.h>
#include <wlr/types/wlr_layer_shell_v1.h>
#include <wlr/types/wlr_output.h>
#include <wlr/types/wlr_output_layout.h>
#include <wlr/types/wlr_output_management_v1.h>
#include <wlr/types/wlr_pointer.h>
#include <wlr/types/wlr_pointer_constraints_v1.h>
#include <wlr/types/wlr_presentation_time.h>
#include <wlr/types/wlr_primary_selection_v1.h>
#include <wlr/types/wlr_relative_pointer_v1.h>
#include <wlr/types/wlr_scene.h>
#include <wlr/types/wlr_screencopy_v1.h>
#include <wlr/types/wlr_seat.h>
#include <wlr/types/wlr_session_lock_v1.h>
#include <wlr/types/wlr_single_pixel_buffer_v1.h>
#include <wlr/types/wlr_xdg_foreign_registry.h>
#include <wlr/types/wlr_xdg_foreign_v2.h>
#include <wlr/types/wlr_subcompositor.h>
#include <wlr/types/wlr_tearing_control_v1.h>
#include <wlr/types/wlr_viewporter.h>
#include <wlr/types/wlr_xcursor_manager.h>
#include <wlr/types/wlr_xdg_activation_v1.h>
#include <wlr/types/wlr_xdg_decoration_v1.h>
#include <wlr/types/wlr_xdg_output_v1.h>
#include <wlr/types/wlr_xdg_shell.h>
#include <wlr/util/log.h>
#include <xkbcommon/xkbcommon.h>

// Permanent compile-time ABI assertions matching `@repr(C)` structs in `types.blood`
_Static_assert(sizeof(bloodline_rect_t) == 16, "Rect ABI size mismatch");
_Static_assert(offsetof(bloodline_rect_t, x) == 0, "Rect.x offset mismatch");
_Static_assert(offsetof(bloodline_rect_t, y) == 4, "Rect.y offset mismatch");
_Static_assert(offsetof(bloodline_rect_t, width) == 8, "Rect.width offset mismatch");
_Static_assert(offsetof(bloodline_rect_t, height) == 12, "Rect.height offset mismatch");
_Static_assert(sizeof(bloodline_placement_t) == 32, "Placement ABI size mismatch");
_Static_assert(offsetof(bloodline_placement_t, window_id) == 0, "Placement.window_id offset mismatch");
_Static_assert(offsetof(bloodline_placement_t, rect) == 8, "Placement.rect offset mismatch");
_Static_assert(offsetof(bloodline_placement_t, layer) == 24, "Placement.layer offset mismatch");
_Static_assert(offsetof(bloodline_placement_t, focused) == 25, "Placement.focused offset mismatch");
_Static_assert(sizeof(bloodline_event_t) == 32, "CompositorEvent ABI size mismatch");

#define BLOODLINE_EVENT_QUEUE_CAP 512
#define BLOODLINE_BORDER_PX 2
#define BLOODLINE_TAB_W 12
#define BLOODLINE_TAB_H 4

// Obsidian & Crimson sRGB palette (from BRAND.md)
static const float COLOR_OBSIDIAN[4] = { 0.063f, 0.063f, 0.082f, 1.0f };       // #101015
static const float COLOR_BORDER_ACTIVE[4] = { 1.000f, 0.278f, 0.412f, 1.0f };  // #FF4769
static const float COLOR_BORDER_INACTIVE[4] = { 0.408f, 0.384f, 0.439f, 1.0f }; // #686270
static const float COLOR_FOCUS_TAB[4] = { 1.000f, 0.510f, 0.573f, 1.0f };      // #FF8292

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

struct bloodline_output {
    struct wl_list link;
    struct bloodline_backend *backend;
    struct wlr_output *wlr_output;
    struct wlr_scene_rect *bg_rect;
    uint64_t id;
    struct wl_listener frame;
    struct wl_listener request_state;
    struct wl_listener destroy;
};

#define BLOODLINE_MAX_BAR_BUTTONS 6

struct bloodline_bar_button {
    float color[4];
    int32_t size;
    char action[128];
};

struct bloodline_toplevel {
    struct wl_list link;
    struct bloodline_backend *backend;
    struct wlr_xdg_toplevel *xdg_toplevel;
    struct wlr_scene_tree *frame_tree;
    struct wlr_scene_tree *surface_tree;
    struct wlr_scene_rect *border_top;
    struct wlr_scene_rect *border_bottom;
    struct wlr_scene_rect *border_left;
    struct wlr_scene_rect *border_right;
    struct wlr_scene_rect *focus_tab;
    struct wlr_scene_rect *bar_bg;
    struct wlr_scene_rect *bar_accent;
    struct wlr_scene_rect *bar_btn[BLOODLINE_MAX_BAR_BUTTONS];
    uint64_t id;
    bool mapped;
    bool last_activated;
    bool last_fullscreen;
    int32_t last_w;
    int32_t last_h;
    int32_t frame_x;
    int32_t frame_y;
    int32_t frame_w;
    int32_t frame_h;
    int32_t bar_h;
    bool bar_disabled;
    struct wl_listener map;
    struct wl_listener unmap;
    struct wl_listener commit;
    struct wl_listener destroy;
    struct wl_listener request_move;
    struct wl_listener request_resize;
    struct wl_listener request_maximize;
    struct wl_listener request_fullscreen;
};

struct bloodline_popup {
    struct wlr_xdg_popup *xdg_popup;
    struct wl_listener commit;
    struct wl_listener destroy;
};

struct bloodline_keyboard {
    struct wl_list link;
    struct bloodline_backend *backend;
    struct wlr_keyboard *wlr_keyboard;
    struct wl_listener modifiers;
    struct wl_listener key;
    struct wl_listener destroy;
};

struct bloodline_layer_surface {
    struct wl_list link;
    struct bloodline_backend *backend;
    struct wlr_layer_surface_v1 *layer_surface;
    struct wlr_scene_layer_surface_v1 *scene_layer;
    struct wl_listener map;
    struct wl_listener unmap;
    struct wl_listener commit;
    struct wl_listener destroy;
};

struct bloodline_backend {
    struct wl_display *display;
    struct wl_event_loop *event_loop;
    struct wlr_backend *wlr_backend;
    struct wlr_renderer *renderer;
    struct wlr_allocator *allocator;
    struct wlr_scene *scene;
    struct wlr_scene_output_layout *scene_layout;

    // Ordered z-layers matching Wayland layer-shell + bloodline.types.ZLayer
    struct wlr_scene_tree *layer_background;
    struct wlr_scene_tree *layer_bottom;
    struct wlr_scene_tree *layer_tiled;
    struct wlr_scene_tree *layer_floating;
    struct wlr_scene_tree *layer_top;
    struct wlr_scene_tree *layer_fullscreen;
    struct wlr_scene_tree *layer_overlay;

    struct wlr_xdg_shell *xdg_shell;
    struct wl_listener new_xdg_toplevel;
    struct wl_listener new_xdg_popup;
    struct wl_list toplevels;

    // Wayland desktop protocols (layer-shell, cursor-shape, xdg-activation, xdg-decoration)
    struct wlr_layer_shell_v1 *layer_shell;
    struct wl_listener new_layer_surface;
    struct wl_list layer_surfaces;
    struct wlr_cursor_shape_manager_v1 *cursor_shape_mgr;
    struct wl_listener request_set_shape;
    struct wlr_xdg_activation_v1 *xdg_activation;
    struct wl_listener request_activate;
    struct wlr_xdg_decoration_manager_v1 *xdg_decoration_mgr;
    struct wl_listener new_toplevel_decoration;
    struct wlr_idle_notifier_v1 *idle_notifier;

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
    struct wl_listener output_layout_change;
    struct wl_list outputs;
    struct wl_listener new_output;

    // Private per-instance Unix domain socket for blctl / bloodline-bar IPC
    int ipc_fd;
    char ipc_path[108];
    struct wl_event_source *ipc_event_source;
    struct wl_event_source *sigterm_source;
    struct wl_event_source *sigint_source;
    bool ipc_pending;

    const char *socket;
    uint64_t next_output_id;
    uint64_t next_window_id;
    uint64_t focused_window_id;
    uint32_t mod_mask;
    bool should_quit;

    // Live-configurable border, focus-tab & active Pulse visuals
    int32_t border_px;
    float color_active[4];
    float color_inactive[4];
    float color_tab[4];
    bool show_focus_tab;
    uint64_t pulse_window_id;
    uint32_t pulse_intensity_255;

    // Live-configurable Hyprbars-style Blood top bar
    bool bar_enabled;
    int32_t bar_height;
    float bar_color_active[4];
    float bar_color_inactive[4];
    float bar_color_accent[4];
    int32_t bar_padding;
    int32_t bar_button_padding;
    bool bar_buttons_left;
    bool bar_precedence_over_border;
    int32_t bar_button_count;
    struct bloodline_bar_button bar_buttons[BLOODLINE_MAX_BAR_BUTTONS];

    bloodline_event_t ev_queue[BLOODLINE_EVENT_QUEUE_CAP];
    size_t ev_head;
    size_t ev_tail;
    size_t ev_count;
};

static void reap_zombies(void) {
    while (waitpid(-1, NULL, WNOHANG) > 0) {
    }
}

static void push_event(struct bloodline_backend *b, bloodline_event_t ev) {
    // Coalesce consecutive pointer motion events so lifecycle/button events are never dropped
    if (ev.kind == EV_POINTER_MOTION && b->ev_count > 0) {
        size_t last = (b->ev_tail + BLOODLINE_EVENT_QUEUE_CAP - 1) % BLOODLINE_EVENT_QUEUE_CAP;
        if (b->ev_queue[last].kind == EV_POINTER_MOTION) {
            b->ev_queue[last] = ev;
            return;
        }
    }
    if (b->ev_count >= BLOODLINE_EVENT_QUEUE_CAP) {
        // Only drop motion events when full; preserve lifecycle and input transitions
        if (ev.kind == EV_POINTER_MOTION) {
            return;
        }
        b->ev_head = (b->ev_head + 1) % BLOODLINE_EVENT_QUEUE_CAP;
        b->ev_count--;
    }
    b->ev_queue[b->ev_tail] = ev;
    b->ev_tail = (b->ev_tail + 1) % BLOODLINE_EVENT_QUEUE_CAP;
    b->ev_count++;
}

static bool pop_event(struct bloodline_backend *b, bloodline_event_t *out) {
    if (b->ev_count == 0) {
        return false;
    }
    *out = b->ev_queue[b->ev_head];
    b->ev_head = (b->ev_head + 1) % BLOODLINE_EVENT_QUEUE_CAP;
    b->ev_count--;
    return true;
}

static struct bloodline_toplevel *find_toplevel(struct bloodline_backend *b, uint64_t id) {
    struct bloodline_toplevel *t;
    wl_list_for_each(t, &b->toplevels, link) {
        if (t->id == id) {
            return t;
        }
    }
    return NULL;
}

static struct bloodline_toplevel *toplevel_at(
    struct bloodline_backend *b,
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
    if (surface) {
        *surface = scene_surface->surface;
    }

    struct wlr_scene_tree *tree = node->parent;
    while (tree && !tree->node.data) {
        tree = tree->node.parent;
    }
    return tree ? (struct bloodline_toplevel *)tree->node.data : NULL;
}

/* ==================== Private Per-Instance IPC Socket ==================== */

static bool ensure_private_runtime_dir(char *dir_out, size_t cap) {
    const char *runtime = getenv("XDG_RUNTIME_DIR");
    if (!runtime || runtime[0] != '/') {
        return false;
    }
    int n = snprintf(dir_out, cap, "%s/bloodline", runtime);
    if (n <= 0 || (size_t)n >= cap) {
        return false;
    }
    if (mkdir(dir_out, 0700) < 0 && errno != EEXIST) {
        return false;
    }
    struct stat st;
    if (lstat(dir_out, &st) < 0 || !S_ISDIR(st.st_mode) || st.st_uid != getuid()) {
        return false;
    }
    if ((st.st_mode & 0777) != 0700 && chmod(dir_out, 0700) < 0) {
        return false;
    }
    return true;
}

static bool build_ipc_socket_path(const char *wayland_display, char *out, size_t cap) {
    char dir[96];
    if (!ensure_private_runtime_dir(dir, sizeof(dir))) {
        return false;
    }
    const char *suffix = (wayland_display && wayland_display[0]) ? wayland_display : "control";
    int n = snprintf(out, cap, "%s/%s.sock", dir, suffix);
    return n > 0 && (size_t)n < cap;
}

static int ipc_server_open(const char *wayland_display, char *path_out, size_t path_cap) {
    if (!build_ipc_socket_path(wayland_display, path_out, path_cap)) {
        path_out[0] = '\0';
        return -1;
    }
    struct sockaddr_un addr;
    if (strlen(path_out) >= sizeof(addr.sun_path)) {
        path_out[0] = '\0';
        return -1;
    }
    unlink(path_out);

    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0) {
        path_out[0] = '\0';
        return -1;
    }

    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    memcpy(addr.sun_path, path_out, strlen(path_out) + 1);

    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        close(fd);
        path_out[0] = '\0';
        return -1;
    }
    if (chmod(path_out, 0600) < 0 || listen(fd, 16) < 0) {
        close(fd);
        unlink(path_out);
        path_out[0] = '\0';
        return -1;
    }
    return fd;
}

/* ==================== Output handling ==================== */

static void emit_all_output_boxes(struct bloodline_backend *b) {
    struct bloodline_output *output;
    wl_list_for_each(output, &b->outputs, link) {
        struct wlr_box box;
        wlr_output_layout_get_box(b->output_layout, output->wlr_output, &box);
        int32_t w = box.width > 0 ? box.width : 1280;
        int32_t h = box.height > 0 ? box.height : 720;
        if (output->bg_rect) {
            wlr_scene_node_set_position(&output->bg_rect->node, box.x, box.y);
            wlr_scene_rect_set_size(output->bg_rect, w, h);
        }
        bloodline_event_t ev = {
            .kind = EV_OUTPUT_ADDED,
            .id = output->id,
            .a = box.x,
            .b = box.y,
            .c = w,
            .d = h,
        };
        push_event(b, ev);
    }
}

static void handle_output_layout_change(struct wl_listener *listener, void *data) {
    (void)data;
    struct bloodline_backend *b = wl_container_of(listener, b, output_layout_change);
    emit_all_output_boxes(b);
}

static void output_frame(struct wl_listener *listener, void *data) {
    (void)data;
    struct bloodline_output *output = wl_container_of(listener, output, frame);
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
    struct bloodline_output *output = wl_container_of(listener, output, request_state);
    const struct wlr_output_event_request_state *event = data;
    if (!wlr_output_commit_state(output->wlr_output, event->state)) {
        return;
    }
    emit_all_output_boxes(output->backend);
}

static void output_destroy(struct wl_listener *listener, void *data) {
    (void)data;
    struct bloodline_output *output = wl_container_of(listener, output, destroy);
    bloodline_event_t ev = { .kind = EV_OUTPUT_REMOVED, .id = output->id };
    push_event(output->backend, ev);

    if (output->bg_rect) {
        wlr_scene_node_destroy(&output->bg_rect->node);
    }
    wl_list_remove(&output->frame.link);
    wl_list_remove(&output->request_state.link);
    wl_list_remove(&output->destroy.link);
    wl_list_remove(&output->link);
    free(output);
}

static void server_new_output(struct wl_listener *listener, void *data) {
    struct bloodline_backend *b = wl_container_of(listener, b, new_output);
    struct wlr_output *wlr_output = data;

    if (!wlr_output_init_render(wlr_output, b->allocator, b->renderer)) {
        return;
    }

    struct wlr_output_state state;
    wlr_output_state_init(&state);
    wlr_output_state_set_enabled(&state, true);

    struct wlr_output_mode *mode = wlr_output_preferred_mode(wlr_output);
    if (mode) {
        wlr_output_state_set_mode(&state, mode);
    }
    if (!wlr_output_commit_state(wlr_output, &state)) {
        wlr_output_state_finish(&state);
        return;
    }
    wlr_output_state_finish(&state);

    struct bloodline_output *output = calloc(1, sizeof(*output));
    if (!output) {
        return;
    }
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
    if (l_output && scene_output) {
        wlr_scene_output_layout_add_output(b->scene_layout, l_output, scene_output);
    }

    struct wlr_box box;
    wlr_output_layout_get_box(b->output_layout, wlr_output, &box);
    int32_t w = box.width > 0 ? box.width : 1280;
    int32_t h = box.height > 0 ? box.height : 720;
    output->bg_rect = wlr_scene_rect_create(b->layer_background, w, h, COLOR_OBSIDIAN);
    if (output->bg_rect) {
        wlr_scene_node_set_position(&output->bg_rect->node, box.x, box.y);
    }
    emit_all_output_boxes(b);
}

/* ==================== XDG Shell & Decoration handling ==================== */

static void handle_new_toplevel_decoration(struct wl_listener *listener, void *data) {
    (void)listener;
    struct wlr_xdg_toplevel_decoration_v1 *deco = data;
    if (deco->toplevel->base->initialized) {
        wlr_xdg_toplevel_decoration_v1_set_mode(deco, WLR_XDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE);
    }
}

static void xdg_toplevel_map(struct wl_listener *listener, void *data) {
    (void)data;
    struct bloodline_toplevel *t = wl_container_of(listener, t, map);
    t->mapped = true;

    int32_t floating_hint = (t->xdg_toplevel->parent != NULL) ? 1 : 0;
    bloodline_event_t ev = {
        .kind = EV_WINDOW_MAPPED,
        .id = t->id,
        .a = floating_hint,
    };
    push_event(t->backend, ev);
}

static void xdg_toplevel_unmap(struct wl_listener *listener, void *data) {
    (void)data;
    struct bloodline_toplevel *t = wl_container_of(listener, t, unmap);
    t->mapped = false;
    t->last_w = 0;
    t->last_h = 0;
    t->last_activated = false;
    t->last_fullscreen = false;
    if (t->backend->focused_window_id == t->id) {
        t->backend->focused_window_id = 0;
    }
    bloodline_event_t ev = {
        .kind = EV_WINDOW_UNMAPPED,
        .id = t->id,
    };
    push_event(t->backend, ev);
}

static void xdg_toplevel_commit(struct wl_listener *listener, void *data) {
    (void)data;
    struct bloodline_toplevel *t = wl_container_of(listener, t, commit);
    if (t->xdg_toplevel->base->initial_commit && t->xdg_toplevel->base->initialized) {
        wlr_xdg_toplevel_set_size(t->xdg_toplevel, 0, 0);
    }
}

static void xdg_toplevel_destroy(struct wl_listener *listener, void *data) {
    (void)data;
    struct bloodline_toplevel *t = wl_container_of(listener, t, destroy);
    wl_list_remove(&t->map.link);
    wl_list_remove(&t->unmap.link);
    wl_list_remove(&t->commit.link);
    wl_list_remove(&t->destroy.link);
    wl_list_remove(&t->request_move.link);
    wl_list_remove(&t->request_resize.link);
    wl_list_remove(&t->request_maximize.link);
    wl_list_remove(&t->request_fullscreen.link);
    wl_list_remove(&t->link);
    t->xdg_toplevel->base->data = NULL;
    if (t->frame_tree) {
        wlr_scene_node_destroy(&t->frame_tree->node);
    }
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

static void xdg_toplevel_request_maximize(struct wl_listener *listener, void *data) {
    (void)data;
    struct bloodline_toplevel *t = wl_container_of(listener, t, request_maximize);
    if (t->xdg_toplevel->base->initialized) {
        wlr_xdg_surface_schedule_configure(t->xdg_toplevel->base);
    }
}

static void xdg_toplevel_request_fullscreen(struct wl_listener *listener, void *data) {
    (void)data;
    struct bloodline_toplevel *t = wl_container_of(listener, t, request_fullscreen);
    if (t->xdg_toplevel->base->initialized) {
        wlr_xdg_surface_schedule_configure(t->xdg_toplevel->base);
    }
}

static void server_new_xdg_toplevel(struct wl_listener *listener, void *data) {
    struct bloodline_backend *b = wl_container_of(listener, b, new_xdg_toplevel);
    struct wlr_xdg_toplevel *xdg_toplevel = data;

    struct bloodline_toplevel *t = calloc(1, sizeof(*t));
    if (!t) {
        return;
    }
    t->backend = b;
    t->xdg_toplevel = xdg_toplevel;
    t->id = b->next_window_id++;

    t->frame_tree = wlr_scene_tree_create(b->layer_tiled);
    if (!t->frame_tree) {
        free(t);
        return;
    }
    t->frame_tree->node.data = t;
    t->border_top = wlr_scene_rect_create(t->frame_tree, 1, BLOODLINE_BORDER_PX, COLOR_BORDER_INACTIVE);
    t->border_bottom = wlr_scene_rect_create(t->frame_tree, 1, BLOODLINE_BORDER_PX, COLOR_BORDER_INACTIVE);
    t->border_left = wlr_scene_rect_create(t->frame_tree, BLOODLINE_BORDER_PX, 1, COLOR_BORDER_INACTIVE);
    t->border_right = wlr_scene_rect_create(t->frame_tree, BLOODLINE_BORDER_PX, 1, COLOR_BORDER_INACTIVE);
    t->focus_tab = wlr_scene_rect_create(t->frame_tree, BLOODLINE_TAB_W, BLOODLINE_TAB_H, COLOR_FOCUS_TAB);
    t->bar_bg = wlr_scene_rect_create(t->frame_tree, 1, 1, COLOR_BORDER_INACTIVE);
    t->bar_accent = wlr_scene_rect_create(t->frame_tree, 1, 2, COLOR_FOCUS_TAB);
    wlr_scene_node_set_enabled(&t->bar_bg->node, false);
    wlr_scene_node_set_enabled(&t->bar_accent->node, false);
    for (int i = 0; i < BLOODLINE_MAX_BAR_BUTTONS; i++) {
        t->bar_btn[i] = wlr_scene_rect_create(t->frame_tree, 12, 12, COLOR_FOCUS_TAB);
        wlr_scene_node_set_enabled(&t->bar_btn[i]->node, false);
    }

    t->surface_tree = wlr_scene_xdg_surface_create(t->frame_tree, xdg_toplevel->base);
    if (!t->surface_tree) {
        wlr_scene_node_destroy(&t->frame_tree->node);
        free(t);
        return;
    }
    t->surface_tree->node.data = t;
    xdg_toplevel->base->data = t->surface_tree;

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
    t->request_maximize.notify = xdg_toplevel_request_maximize;
    wl_signal_add(&xdg_toplevel->events.request_maximize, &t->request_maximize);
    t->request_fullscreen.notify = xdg_toplevel_request_fullscreen;
    wl_signal_add(&xdg_toplevel->events.request_fullscreen, &t->request_fullscreen);

    wl_list_insert(&b->toplevels, &t->link);
}

static void xdg_popup_commit(struct wl_listener *listener, void *data) {
    (void)data;
    struct bloodline_popup *p = wl_container_of(listener, p, commit);
    if (p->xdg_popup->base->initial_commit) {
        wlr_xdg_surface_schedule_configure(p->xdg_popup->base);
    }
}

static void xdg_popup_destroy(struct wl_listener *listener, void *data) {
    (void)data;
    struct bloodline_popup *p = wl_container_of(listener, p, destroy);
    wl_list_remove(&p->commit.link);
    wl_list_remove(&p->destroy.link);
    p->xdg_popup->base->data = NULL;
    free(p);
}

static void server_new_xdg_popup(struct wl_listener *listener, void *data) {
    (void)listener;
    struct wlr_xdg_popup *xdg_popup = data;

    struct bloodline_popup *p = calloc(1, sizeof(*p));
    if (!p) {
        return;
    }
    p->xdg_popup = xdg_popup;

    if (xdg_popup->parent) {
        struct wlr_xdg_surface *parent = wlr_xdg_surface_try_from_wlr_surface(xdg_popup->parent);
        if (parent && parent->data) {
            struct wlr_scene_tree *parent_tree = parent->data;
            xdg_popup->base->data = wlr_scene_xdg_surface_create(parent_tree, xdg_popup->base);
        }
    }

    p->commit.notify = xdg_popup_commit;
    wl_signal_add(&xdg_popup->base->surface->events.commit, &p->commit);
    p->destroy.notify = xdg_popup_destroy;
    wl_signal_add(&xdg_popup->events.destroy, &p->destroy);
}

/* ==================== Keyboard & Pointer handling ==================== */

static bool handle_keybinding(struct bloodline_backend *b, uint32_t mods, xkb_keysym_t sym) {
    bool shift = (mods & WLR_MODIFIER_SHIFT) != 0;
    int32_t code = 0;
    int32_t arg = 0;

    if (sym == XKB_KEY_Return) {
        code = 12;
    } else if (sym == XKB_KEY_q || sym == XKB_KEY_Q) {
        code = 8;
    } else if (sym == XKB_KEY_j || sym == XKB_KEY_Tab) {
        code = 1;
    } else if (sym == XKB_KEY_k) {
        code = 2;
    } else if (sym == XKB_KEY_space) {
        code = 3;
    } else if (sym == XKB_KEY_f || sym == XKB_KEY_F) {
        code = 4;
    } else if (sym == XKB_KEY_m || sym == XKB_KEY_M) {
        code = 5;
    } else if (sym == XKB_KEY_l) {
        code = 6;
    } else if (sym == XKB_KEY_h) {
        code = 7;
    } else if (sym == XKB_KEY_o || sym == XKB_KEY_O) {
        code = 11;
    } else if (sym == XKB_KEY_s || sym == XKB_KEY_S) {
        code = shift ? 15 : 14;
    } else if (sym == XKB_KEY_g || sym == XKB_KEY_G) {
        code = 16;
    } else if (sym == XKB_KEY_n || sym == XKB_KEY_N) {
        code = 17; arg = shift ? 1 : 0;
    } else if (sym == XKB_KEY_r || sym == XKB_KEY_R) {
        code = 18;
    } else if (sym == XKB_KEY_d || sym == XKB_KEY_D) {
        code = 19;
    } else if (sym == XKB_KEY_Left) {
        code = shift ? 21 : 20; arg = 0;
    } else if (sym == XKB_KEY_Right) {
        code = shift ? 21 : 20; arg = 1;
    } else if (sym == XKB_KEY_Up) {
        code = shift ? 21 : 20; arg = 2;
    } else if (sym == XKB_KEY_Down) {
        code = shift ? 21 : 20; arg = 3;
    } else if (sym == XKB_KEY_p || sym == XKB_KEY_P) {
        code = 22;
    } else if (sym == XKB_KEY_slash || sym == XKB_KEY_question) {
        code = 23;
    } else if (shift && (sym == XKB_KEY_C || sym == XKB_KEY_c)) {
        code = 24;
    } else if (sym == XKB_KEY_Escape || (shift && (sym == XKB_KEY_E || sym == XKB_KEY_e))) {
        code = 13;
    } else if (sym >= XKB_KEY_1 && sym <= XKB_KEY_9) {
        code = shift ? 10 : 9;
        arg = (int32_t)(sym - XKB_KEY_1 + 1);
    } else {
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

    bloodline_event_t ev = {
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
    struct bloodline_keyboard *kb = wl_container_of(listener, kb, modifiers);
    wlr_seat_set_keyboard(kb->backend->seat, kb->wlr_keyboard);
    wlr_seat_keyboard_notify_modifiers(kb->backend->seat, &kb->wlr_keyboard->modifiers);
}

static void keyboard_handle_key(struct wl_listener *listener, void *data) {
    struct bloodline_keyboard *kb = wl_container_of(listener, kb, key);
    struct bloodline_backend *b = kb->backend;
    struct wlr_keyboard_key_event *event = data;

    if (b->idle_notifier) {
        wlr_idle_notifier_v1_notify_activity(b->idle_notifier, b->seat);
    }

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
    struct bloodline_keyboard *kb = wl_container_of(listener, kb, destroy);
    wl_list_remove(&kb->modifiers.link);
    wl_list_remove(&kb->key.link);
    wl_list_remove(&kb->destroy.link);
    wl_list_remove(&kb->link);
    free(kb);
}

static void server_new_keyboard(struct bloodline_backend *b, struct wlr_input_device *device) {
    struct wlr_keyboard *wlr_keyboard = wlr_keyboard_from_input_device(device);
    struct bloodline_keyboard *kb = calloc(1, sizeof(*kb));
    if (!kb) {
        return;
    }
    kb->backend = b;
    kb->wlr_keyboard = wlr_keyboard;

    struct xkb_context *context = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    if (!context) {
        free(kb);
        return;
    }
    struct xkb_keymap *keymap = xkb_keymap_new_from_names(context, NULL, XKB_KEYMAP_COMPILE_NO_FLAGS);
    if (!keymap) {
        xkb_context_unref(context);
        free(kb);
        return;
    }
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

static void process_cursor_motion(struct bloodline_backend *b, uint32_t time) {
    if (b->idle_notifier) {
        wlr_idle_notifier_v1_notify_activity(b->idle_notifier, b->seat);
    }

    double sx = 0, sy = 0;
    struct wlr_surface *surface = NULL;
    struct bloodline_toplevel *t = toplevel_at(b, b->cursor->x, b->cursor->y, &surface, &sx, &sy);

    bloodline_event_t ev = {
        .kind = EV_POINTER_MOTION,
        .id = t ? t->id : 0,
        .a = (int32_t)b->cursor->x,
        .b = (int32_t)b->cursor->y,
    };
    push_event(b, ev);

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
    struct bloodline_backend *b = wl_container_of(listener, b, cursor_motion);
    struct wlr_pointer_motion_event *event = data;
    wlr_cursor_move(b->cursor, &event->pointer->base, event->delta_x, event->delta_y);
    process_cursor_motion(b, event->time_msec);
}

static void server_cursor_motion_absolute(struct wl_listener *listener, void *data) {
    struct bloodline_backend *b = wl_container_of(listener, b, cursor_motion_absolute);
    struct wlr_pointer_motion_absolute_event *event = data;
    wlr_cursor_warp_absolute(b->cursor, &event->pointer->base, event->x, event->y);
    process_cursor_motion(b, event->time_msec);
}

static void server_cursor_button(struct wl_listener *listener, void *data) {
    struct bloodline_backend *b = wl_container_of(listener, b, cursor_button);
    struct wlr_pointer_button_event *event = data;

    struct wlr_keyboard *kb = wlr_seat_get_keyboard(b->seat);
    uint32_t mods = kb ? wlr_keyboard_get_modifiers(kb) : 0;
    bool mod_held = (mods & b->mod_mask) != 0;

    double sx = 0, sy = 0;
    struct wlr_surface *surface = NULL;
    struct bloodline_toplevel *t = toplevel_at(b, b->cursor->x, b->cursor->y, &surface, &sx, &sy);

    int32_t btn = 0;
    if (event->button == BTN_LEFT) {
        btn = 1;
    } else if (event->button == BTN_RIGHT) {
        btn = 2;
    }

    if (btn == 1 && event->state == WL_POINTER_BUTTON_STATE_PRESSED && !mod_held && t && t->bar_h > 0) {
        int32_t lx = (int32_t)b->cursor->x - t->frame_x;
        int32_t ly = (int32_t)b->cursor->y - t->frame_y;
        int32_t bw = b->border_px;
        int32_t bar_y0 = b->bar_precedence_over_border ? 0 : bw;
        if (ly >= bar_y0 && ly < bar_y0 + t->bar_h && b->bar_button_count > 0) {
            int32_t pad = b->bar_padding;
            int32_t bpad = b->bar_button_padding;
            int32_t cursor_x = b->bar_buttons_left ? (bw + pad) : (t->frame_w - bw - pad);
            for (int i = 0; i < b->bar_button_count; i++) {
                int32_t sz = b->bar_buttons[i].size;
                int32_t bx = b->bar_buttons_left ? cursor_x : (cursor_x - sz);
                int32_t by = bar_y0 + (t->bar_h > sz ? (t->bar_h - sz) / 2 : 0);
                if (lx >= bx && lx < bx + sz && ly >= by && ly < by + sz) {
                    const char *act = b->bar_buttons[i].action;
                    if (strcmp(act, "close") == 0) {
                        wlr_xdg_toplevel_send_close(t->xdg_toplevel);
                    } else if (strcmp(act, "fullscreen") == 0) {
                        bloodline_event_t kev = { .kind = EV_KEY_ACTION, .id = t->id, .a = 4, .b = 0 };
                        push_event(b, kev);
                    } else if (strcmp(act, "togglefloating") == 0 || strcmp(act, "float") == 0) {
                        bloodline_event_t kev = { .kind = EV_KEY_ACTION, .id = t->id, .a = 3, .b = 0 };
                        push_event(b, kev);
                    } else if (act[0] != '\0') {
                        bloodline_backend_spawn_cmd((const uint8_t *)act, strlen(act));
                    }
                    return;
                }
                if (b->bar_buttons_left) {
                    cursor_x += sz + bpad;
                } else {
                    cursor_x -= (sz + bpad);
                }
            }
        }
    }

    if (btn != 0) {
        bloodline_event_t ev = {
            .kind = EV_POINTER_BUTTON,
            .id = t ? t->id : 0,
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
    struct bloodline_backend *b = wl_container_of(listener, b, cursor_axis);
    struct wlr_pointer_axis_event *event = data;
    wlr_seat_pointer_notify_axis(
        b->seat, event->time_msec, event->orientation,
        event->delta, event->delta_discrete, event->source, event->relative_direction
    );
}

static void server_cursor_frame(struct wl_listener *listener, void *data) {
    (void)data;
    struct bloodline_backend *b = wl_container_of(listener, b, cursor_frame);
    wlr_seat_pointer_notify_frame(b->seat);
}

static void server_new_input(struct wl_listener *listener, void *data) {
    struct bloodline_backend *b = wl_container_of(listener, b, new_input);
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
    struct bloodline_backend *b = wl_container_of(listener, b, request_cursor);
    struct wlr_seat_pointer_request_set_cursor_event *event = data;
    if (b->seat->pointer_state.focused_client == event->seat_client) {
        wlr_cursor_set_surface(b->cursor, event->surface, event->hotspot_x, event->hotspot_y);
    }
}

static void seat_request_set_selection(struct wl_listener *listener, void *data) {
    struct bloodline_backend *b = wl_container_of(listener, b, request_set_selection);
    struct wlr_seat_request_set_selection_event *event = data;
    wlr_seat_set_selection(b->seat, event->source, event->serial);
}

static struct wlr_scene_tree *layer_tree_for(struct bloodline_backend *b, enum zwlr_layer_shell_v1_layer layer) {
    switch (layer) {
        case ZWLR_LAYER_SHELL_V1_LAYER_BACKGROUND: return b->layer_background;
        case ZWLR_LAYER_SHELL_V1_LAYER_BOTTOM:     return b->layer_bottom;
        case ZWLR_LAYER_SHELL_V1_LAYER_TOP:        return b->layer_top;
        case ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY:    return b->layer_overlay;
        default:                                   return b->layer_top;
    }
}

static void arrange_layer_surfaces_for_output(struct bloodline_backend *b, struct wlr_output *wlr_out) {
    if (!b || !wlr_out) {
        return;
    }
    struct wlr_box full_area = {0};
    wlr_output_layout_get_box(b->output_layout, wlr_out, &full_area);
    if (full_area.width <= 0 || full_area.height <= 0) {
        return;
    }
    struct wlr_box usable_area = full_area;

    // First pass: exclusive-zone layer surfaces (Waybar, docks, panels)
    struct bloodline_layer_surface *ls;
    wl_list_for_each(ls, &b->layer_surfaces, link) {
        if (!ls->layer_surface->initialized) {
            continue;
        }
        if (ls->layer_surface->output == wlr_out && ls->layer_surface->current.exclusive_zone > 0) {
            wlr_scene_layer_surface_v1_configure(ls->scene_layer, &full_area, &usable_area);
        }
    }
    // Second pass: non-exclusive overlays (Fuzzel, Rofi, Mako, Swaybg)
    wl_list_for_each(ls, &b->layer_surfaces, link) {
        if (!ls->layer_surface->initialized) {
            continue;
        }
        if (ls->layer_surface->output == wlr_out && ls->layer_surface->current.exclusive_zone <= 0) {
            wlr_scene_layer_surface_v1_configure(ls->scene_layer, &full_area, &usable_area);
        }
    }

    // Notify Blood core of updated usable area so tiled windows never overlap bars
    struct bloodline_output *out;
    wl_list_for_each(out, &b->outputs, link) {
        if (out->wlr_output == wlr_out) {
            bloodline_event_t ev = {
                .kind = EV_OUTPUT_ADDED,
                .id = out->id,
                .a = usable_area.x,
                .b = usable_area.y,
                .c = usable_area.width > 0 ? usable_area.width : 1,
                .d = usable_area.height > 0 ? usable_area.height : 1,
            };
            push_event(b, ev);
            break;
        }
    }
}

static void layer_surface_map(struct wl_listener *listener, void *data) {
    (void)data;
    struct bloodline_layer_surface *ls = wl_container_of(listener, ls, map);
    arrange_layer_surfaces_for_output(ls->backend, ls->layer_surface->output);
    if (ls->layer_surface->current.keyboard_interactive != ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_NONE) {
        struct wlr_keyboard *kb = wlr_seat_get_keyboard(ls->backend->seat);
        if (kb) {
            wlr_seat_keyboard_notify_enter(
                ls->backend->seat,
                ls->layer_surface->surface,
                kb->keycodes,
                kb->num_keycodes,
                &kb->modifiers
            );
        }
    }
}

static void layer_surface_unmap(struct wl_listener *listener, void *data) {
    (void)data;
    struct bloodline_layer_surface *ls = wl_container_of(listener, ls, unmap);
    arrange_layer_surfaces_for_output(ls->backend, ls->layer_surface->output);
}

static void layer_surface_commit(struct wl_listener *listener, void *data) {
    (void)data;
    struct bloodline_layer_surface *ls = wl_container_of(listener, ls, commit);
    if (!ls->layer_surface->initialized) {
        return;
    }
    if (ls->layer_surface->current.committed & WLR_LAYER_SURFACE_V1_STATE_LAYER) {
        struct wlr_scene_tree *dst = layer_tree_for(ls->backend, ls->layer_surface->current.layer);
        wlr_scene_node_reparent(&ls->scene_layer->tree->node, dst);
    }
    if (ls->layer_surface->initial_commit || ls->layer_surface->current.committed != 0) {
        arrange_layer_surfaces_for_output(ls->backend, ls->layer_surface->output);
    }
}

static void layer_surface_destroy(struct wl_listener *listener, void *data) {
    (void)data;
    struct bloodline_layer_surface *ls = wl_container_of(listener, ls, destroy);
    struct wlr_output *out = ls->layer_surface->output;
    struct bloodline_backend *b = ls->backend;
    wl_list_remove(&ls->map.link);
    wl_list_remove(&ls->unmap.link);
    wl_list_remove(&ls->commit.link);
    wl_list_remove(&ls->destroy.link);
    wl_list_remove(&ls->link);
    free(ls);
    arrange_layer_surfaces_for_output(b, out);
}

static void server_new_layer_surface(struct wl_listener *listener, void *data) {
    struct bloodline_backend *b = wl_container_of(listener, b, new_layer_surface);
    struct wlr_layer_surface_v1 *layer_surface = data;

    if (!layer_surface->output) {
        struct bloodline_output *first;
        wl_list_for_each(first, &b->outputs, link) {
            layer_surface->output = first->wlr_output;
            break;
        }
        if (!layer_surface->output) {
            wlr_layer_surface_v1_destroy(layer_surface);
            return;
        }
    }

    struct bloodline_layer_surface *ls = calloc(1, sizeof(*ls));
    if (!ls) {
        wlr_layer_surface_v1_destroy(layer_surface);
        return;
    }
    ls->backend = b;
    ls->layer_surface = layer_surface;
    struct wlr_scene_tree *parent = layer_tree_for(b, layer_surface->pending.layer);
    ls->scene_layer = wlr_scene_layer_surface_v1_create(parent, layer_surface);
    if (!ls->scene_layer) {
        free(ls);
        wlr_layer_surface_v1_destroy(layer_surface);
        return;
    }

    ls->map.notify = layer_surface_map;
    wl_signal_add(&layer_surface->surface->events.map, &ls->map);
    ls->unmap.notify = layer_surface_unmap;
    wl_signal_add(&layer_surface->surface->events.unmap, &ls->unmap);
    ls->commit.notify = layer_surface_commit;
    wl_signal_add(&layer_surface->surface->events.commit, &ls->commit);
    ls->destroy.notify = layer_surface_destroy;
    wl_signal_add(&layer_surface->events.destroy, &ls->destroy);

    wl_list_insert(&b->layer_surfaces, &ls->link);
    arrange_layer_surfaces_for_output(b, layer_surface->output);
}

static void handle_cursor_request_set_shape(struct wl_listener *listener, void *data) {
    struct bloodline_backend *b = wl_container_of(listener, b, request_set_shape);
    struct wlr_cursor_shape_manager_v1_request_set_shape_event *event = data;
    struct wlr_seat_client *focused = b->seat->pointer_state.focused_client;
    if (focused == event->seat_client) {
        const char *name = wlr_cursor_shape_v1_name(event->shape);
        if (name) {
            wlr_cursor_set_xcursor(b->cursor, b->cursor_mgr, name);
        }
    }
}

static void handle_xdg_request_activate(struct wl_listener *listener, void *data) {
    struct bloodline_backend *b = wl_container_of(listener, b, request_activate);
    struct wlr_xdg_activation_v1_request_activate_event *event = data;
    if (!event->surface) {
        return;
    }
    struct bloodline_toplevel *t;
    wl_list_for_each(t, &b->toplevels, link) {
        if (t->mapped && t->xdg_toplevel->base->surface == event->surface) {
            struct wlr_keyboard *kb = wlr_seat_get_keyboard(b->seat);
            if (kb) {
                wlr_seat_keyboard_notify_enter(
                    b->seat,
                    t->xdg_toplevel->base->surface,
                    kb->keycodes,
                    kb->num_keycodes,
                    &kb->modifiers
                );
            }
            if (t->xdg_toplevel->base->initialized) {
                wlr_xdg_toplevel_set_activated(t->xdg_toplevel, true);
            }
            break;
        }
    }
}

/* ==================== Public C FFI API ==================== */

static int handle_ipc_readable(int fd, uint32_t mask, void *data) {
    (void)fd;
    (void)mask;
    struct bloodline_backend *b = data;
    if (b) {
        b->ipc_pending = true;
    }
    return 0;
}

static int handle_signal_quit(int sig, void *data) {
    (void)sig;
    struct bloodline_backend *b = data;
    if (b) {
        b->should_quit = true;
        bloodline_event_t ev = { .kind = EV_QUIT_REQUESTED, .id = 0 };
        push_event(b, ev);
    }
    return 0;
}

bloodline_backend_t *bloodline_backend_create(void) {
    signal(SIGPIPE, SIG_IGN);
    wlr_log_init(WLR_INFO, NULL);

    struct bloodline_backend *b = calloc(1, sizeof(*b));
    if (!b) {
        return NULL;
    }
    b->ipc_fd = -1;
    b->next_output_id = 1;
    b->next_window_id = 1;
    b->border_px = BLOODLINE_BORDER_PX;
    memcpy(b->color_active, COLOR_BORDER_ACTIVE, sizeof(b->color_active));
    memcpy(b->color_inactive, COLOR_BORDER_INACTIVE, sizeof(b->color_inactive));
    memcpy(b->color_tab, COLOR_FOCUS_TAB, sizeof(b->color_tab));
    b->show_focus_tab = true;

    const char *mod_env = getenv("BLOODLINE_MOD");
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
        wl_display_destroy(b->display);
        free(b);
        return NULL;
    }

    b->renderer = wlr_renderer_autocreate(b->wlr_backend);
    if (!b->renderer) {
        wlr_backend_destroy(b->wlr_backend);
        wl_display_destroy(b->display);
        free(b);
        return NULL;
    }
    wlr_renderer_init_wl_display(b->renderer, b->display);

    b->allocator = wlr_allocator_autocreate(b->wlr_backend, b->renderer);
    if (!b->allocator) {
        wlr_renderer_destroy(b->renderer);
        wlr_backend_destroy(b->wlr_backend);
        wl_display_destroy(b->display);
        free(b);
        return NULL;
    }

    // Core Wayland & desktop protocols (Hyprland protocol parity)
    wlr_compositor_create(b->display, 5, b->renderer);
    wlr_subcompositor_create(b->display);
    wlr_data_device_manager_create(b->display);
    wlr_primary_selection_v1_device_manager_create(b->display);
    wlr_viewporter_create(b->display);
    wlr_single_pixel_buffer_manager_v1_create(b->display);
    wlr_alpha_modifier_v1_create(b->display);
    wlr_fractional_scale_manager_v1_create(b->display, 1);
    wlr_tearing_control_manager_v1_create(b->display, 1);
    wlr_gamma_control_manager_v1_create(b->display);
    wlr_relative_pointer_manager_v1_create(b->display);
    wlr_pointer_constraints_v1_create(b->display);
    wlr_presentation_create(b->display, b->wlr_backend, 2);
    wlr_screencopy_manager_v1_create(b->display);
    wlr_export_dmabuf_manager_v1_create(b->display);
    wlr_ext_image_copy_capture_manager_v1_create(b->display, 1);
    wlr_ext_output_image_capture_source_manager_v1_create(b->display, 1);
    wlr_foreign_toplevel_manager_v1_create(b->display);
    wlr_ext_foreign_toplevel_list_v1_create(b->display, 1);
    wlr_output_manager_v1_create(b->display);
    wlr_session_lock_manager_v1_create(b->display);
    struct wlr_xdg_foreign_registry *foreign_reg = wlr_xdg_foreign_registry_create(b->display);
    if (foreign_reg) {
        wlr_xdg_foreign_v2_create(b->display, foreign_reg);
    }
    wlr_idle_inhibit_v1_create(b->display);
    b->idle_notifier = wlr_idle_notifier_v1_create(b->display);

    b->xdg_decoration_mgr = wlr_xdg_decoration_manager_v1_create(b->display);
    b->new_toplevel_decoration.notify = handle_new_toplevel_decoration;
    wl_signal_add(&b->xdg_decoration_mgr->events.new_toplevel_decoration, &b->new_toplevel_decoration);

    b->xdg_activation = wlr_xdg_activation_v1_create(b->display);
    b->request_activate.notify = handle_xdg_request_activate;
    wl_signal_add(&b->xdg_activation->events.request_activate, &b->request_activate);

    b->output_layout = wlr_output_layout_create(b->display);
    wlr_xdg_output_manager_v1_create(b->display, b->output_layout);
    b->output_layout_change.notify = handle_output_layout_change;
    wl_signal_add(&b->output_layout->events.change, &b->output_layout_change);

    wl_list_init(&b->outputs);
    b->new_output.notify = server_new_output;
    wl_signal_add(&b->wlr_backend->events.new_output, &b->new_output);

    b->scene = wlr_scene_create();
    b->scene_layout = wlr_scene_attach_output_layout(b->scene, b->output_layout);
    b->layer_background = wlr_scene_tree_create(&b->scene->tree);
    b->layer_bottom = wlr_scene_tree_create(&b->scene->tree);
    b->layer_tiled = wlr_scene_tree_create(&b->scene->tree);
    b->layer_floating = wlr_scene_tree_create(&b->scene->tree);
    b->layer_top = wlr_scene_tree_create(&b->scene->tree);
    b->layer_fullscreen = wlr_scene_tree_create(&b->scene->tree);
    b->layer_overlay = wlr_scene_tree_create(&b->scene->tree);

    wl_list_init(&b->layer_surfaces);
    b->layer_shell = wlr_layer_shell_v1_create(b->display, 4);
    b->new_layer_surface.notify = server_new_layer_surface;
    wl_signal_add(&b->layer_shell->events.new_surface, &b->new_layer_surface);

    wl_list_init(&b->toplevels);
    b->xdg_shell = wlr_xdg_shell_create(b->display, 3);
    b->new_xdg_toplevel.notify = server_new_xdg_toplevel;
    wl_signal_add(&b->xdg_shell->events.new_toplevel, &b->new_xdg_toplevel);
    b->new_xdg_popup.notify = server_new_xdg_popup;
    wl_signal_add(&b->xdg_shell->events.new_popup, &b->new_xdg_popup);

    b->cursor = wlr_cursor_create();
    wlr_cursor_attach_output_layout(b->cursor, b->output_layout);
    b->cursor_mgr = wlr_xcursor_manager_create(NULL, 24);
    b->cursor_shape_mgr = wlr_cursor_shape_manager_v1_create(b->display, 1);
    b->request_set_shape.notify = handle_cursor_request_set_shape;
    wl_signal_add(&b->cursor_shape_mgr->events.request_set_shape, &b->request_set_shape);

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
    if (!b->socket || !wlr_backend_start(b->wlr_backend)) {
        bloodline_backend_destroy(b);
        return NULL;
    }

    b->ipc_fd = ipc_server_open(b->socket, b->ipc_path, sizeof(b->ipc_path));
    if (b->ipc_fd >= 0) {
        setenv("BLOODLINE_SOCKET", b->ipc_path, true);
        b->ipc_event_source = wl_event_loop_add_fd(
            b->event_loop, b->ipc_fd, WL_EVENT_READABLE, handle_ipc_readable, b
        );
    }
    b->sigterm_source = wl_event_loop_add_signal(b->event_loop, SIGTERM, handle_signal_quit, b);
    b->sigint_source = wl_event_loop_add_signal(b->event_loop, SIGINT, handle_signal_quit, b);

    // Default Blood top bar visuals (overridden by bloodline.conf)
    b->bar_enabled = true;
    b->bar_height = 24;
    b->bar_padding = 10;
    b->bar_button_padding = 6;
    b->bar_buttons_left = false;
    b->bar_precedence_over_border = false;
    b->bar_button_count = 0;

    setenv("WAYLAND_DISPLAY", b->socket, true);
    fprintf(stderr, "bloodline: listening on WAYLAND_DISPLAY=%s (mod=%s, ipc=%s)\n",
        b->socket,
        (b->mod_mask == WLR_MODIFIER_ALT) ? "Alt" : "Super",
        b->ipc_fd >= 0 ? b->ipc_path : "disabled");
    return b;
}

int32_t bloodline_backend_poll_event(bloodline_backend_t *backend, bloodline_event_t *out_event, int32_t timeout_ms) {
    if (!backend || !out_event || backend->should_quit) {
        return -1;
    }
    reap_zombies();
    if (pop_event(backend, out_event)) {
        return 1;
    }
    if (backend->ipc_pending) {
        return 0;
    }

    wl_display_flush_clients(backend->display);
    int rc = wl_event_loop_dispatch(backend->event_loop, timeout_ms);
    if (rc < 0 || backend->should_quit) {
        return -1;
    }
    if (pop_event(backend, out_event)) {
        return 1;
    }
    return 0;
}

static void rgba_u32_to_float(uint32_t rgba, float out[4]) {
    out[0] = (float)((rgba >> 24) & 0xFF) / 255.0f;
    out[1] = (float)((rgba >> 16) & 0xFF) / 255.0f;
    out[2] = (float)((rgba >> 8) & 0xFF) / 255.0f;
    out[3] = (float)(rgba & 0xFF) / 255.0f;
}

void bloodline_backend_set_visuals(
    bloodline_backend_t *backend,
    uint32_t border_px,
    uint32_t active_rgba,
    uint32_t inactive_rgba,
    uint32_t tab_rgba,
    bool show_focus_tab
) {
    if (!backend) {
        return;
    }
    backend->border_px = border_px > 16 ? 16 : (int32_t)border_px;
    rgba_u32_to_float(active_rgba, backend->color_active);
    rgba_u32_to_float(inactive_rgba, backend->color_inactive);
    rgba_u32_to_float(tab_rgba, backend->color_tab);
    backend->show_focus_tab = show_focus_tab;
}

void bloodline_backend_set_pulse(
    bloodline_backend_t *backend,
    uint64_t window_id,
    uint32_t intensity_255
) {
    if (!backend) {
        return;
    }
    backend->pulse_window_id = window_id;
    backend->pulse_intensity_255 = intensity_255 > 255 ? 255 : intensity_255;
}

void bloodline_backend_set_bar(
    bloodline_backend_t *backend,
    bool enabled,
    uint32_t height,
    uint32_t active_rgba,
    uint32_t inactive_rgba,
    uint32_t accent_rgba,
    uint32_t padding,
    uint32_t button_padding,
    bool buttons_left,
    bool precedence_over_border
) {
    if (!backend) {
        return;
    }
    backend->bar_enabled = enabled;
    backend->bar_height = height > 64 ? 64 : (int32_t)height;
    rgba_u32_to_float(active_rgba, backend->bar_color_active);
    rgba_u32_to_float(inactive_rgba, backend->bar_color_inactive);
    rgba_u32_to_float(accent_rgba, backend->bar_color_accent);
    backend->bar_padding = padding > 64 ? 64 : (int32_t)padding;
    backend->bar_button_padding = button_padding > 32 ? 32 : (int32_t)button_padding;
    backend->bar_buttons_left = buttons_left;
    backend->bar_precedence_over_border = precedence_over_border;
}

void bloodline_backend_clear_bar_buttons(bloodline_backend_t *backend) {
    if (!backend) {
        return;
    }
    backend->bar_button_count = 0;
}

void bloodline_backend_add_bar_button(
    bloodline_backend_t *backend,
    uint32_t color_rgba,
    uint32_t size,
    const uint8_t *action,
    size_t action_len
) {
    if (!backend || backend->bar_button_count >= BLOODLINE_MAX_BAR_BUTTONS) {
        return;
    }
    struct bloodline_bar_button *btn = &backend->bar_buttons[backend->bar_button_count++];
    rgba_u32_to_float(color_rgba, btn->color);
    btn->size = size < 4 ? 4 : (size > 48 ? 48 : (int32_t)size);
    size_t n = action && action_len > 0 ? action_len : 0;
    if (n >= sizeof(btn->action)) {
        n = sizeof(btn->action) - 1;
    }
    if (n > 0) {
        memcpy(btn->action, action, n);
    }
    btn->action[n] = '\0';
}

static void update_toplevel_frame(struct bloodline_toplevel *win, int32_t w, int32_t h, bool focused, bool fullscreen, bool no_bar) {
    if (!win->border_top || !win->border_bottom || !win->border_left || !win->border_right || !win->focus_tab) {
        return;
    }
    struct bloodline_backend *b = win->backend;
    int32_t bw = b ? b->border_px : BLOODLINE_BORDER_PX;
    bool show_bar = b && b->bar_enabled && b->bar_height > 0 && !fullscreen && !no_bar;
    int32_t bar_h = show_bar ? b->bar_height : 0;
    if (bar_h > 0 && h <= 2 * bw + bar_h + 16) {
        show_bar = false;
        bar_h = 0;
    }
    win->bar_h = bar_h;
    win->bar_disabled = !show_bar;

    // Update Blood top bar & Hyprbars-style clickable buttons
    if (win->bar_bg && win->bar_accent) {
        if (show_bar) {
            int32_t bar_x = b->bar_precedence_over_border ? 0 : bw;
            int32_t bar_y = b->bar_precedence_over_border ? 0 : bw;
            int32_t bar_w = b->bar_precedence_over_border ? w : (w > 2 * bw ? w - 2 * bw : w);
            if (bar_w < 1) bar_w = 1;
            const float *bar_col = focused ? b->bar_color_active : b->bar_color_inactive;

            wlr_scene_node_set_enabled(&win->bar_bg->node, true);
            wlr_scene_rect_set_color(win->bar_bg, bar_col);
            wlr_scene_node_set_position(&win->bar_bg->node, bar_x, bar_y);
            wlr_scene_rect_set_size(win->bar_bg, bar_w, bar_h);

            // Subtle 2px bottom accent hairline on focused window bar
            wlr_scene_node_set_enabled(&win->bar_accent->node, focused);
            if (focused) {
                wlr_scene_rect_set_color(win->bar_accent, b->bar_color_accent);
                wlr_scene_node_set_position(&win->bar_accent->node, bar_x, bar_y + bar_h - 2);
                wlr_scene_rect_set_size(win->bar_accent, bar_w, 2);
                wlr_scene_node_raise_to_top(&win->bar_accent->node);
            }

            int32_t cursor_x = b->bar_buttons_left ? (bar_x + b->bar_padding) : (bar_x + bar_w - b->bar_padding);
            for (int i = 0; i < BLOODLINE_MAX_BAR_BUTTONS; i++) {
                if (!win->bar_btn[i]) continue;
                if (i < b->bar_button_count) {
                    int32_t sz = b->bar_buttons[i].size;
                    if (sz > bar_h - 4 && bar_h > 6) sz = bar_h - 4;
                    int32_t bx = b->bar_buttons_left ? cursor_x : (cursor_x - sz);
                    int32_t by = bar_y + (bar_h > sz ? (bar_h - sz) / 2 : 0);
                    float bcol[4];
                    memcpy(bcol, b->bar_buttons[i].color, sizeof(bcol));
                    if (!focused) {
                        bcol[0] *= 0.55f;
                        bcol[1] *= 0.55f;
                        bcol[2] *= 0.55f;
                    }
                    wlr_scene_node_set_enabled(&win->bar_btn[i]->node, true);
                    wlr_scene_rect_set_color(win->bar_btn[i], bcol);
                    wlr_scene_node_set_position(&win->bar_btn[i]->node, bx, by);
                    wlr_scene_rect_set_size(win->bar_btn[i], sz, sz);
                    wlr_scene_node_raise_to_top(&win->bar_btn[i]->node);
                    if (b->bar_buttons_left) {
                        cursor_x += sz + b->bar_button_padding;
                    } else {
                        cursor_x -= (sz + b->bar_button_padding);
                    }
                } else {
                    wlr_scene_node_set_enabled(&win->bar_btn[i]->node, false);
                }
            }
        } else {
            wlr_scene_node_set_enabled(&win->bar_bg->node, false);
            wlr_scene_node_set_enabled(&win->bar_accent->node, false);
            for (int i = 0; i < BLOODLINE_MAX_BAR_BUTTONS; i++) {
                if (win->bar_btn[i]) wlr_scene_node_set_enabled(&win->bar_btn[i]->node, false);
            }
        }
    }

    if (fullscreen || bw <= 0) {
        wlr_scene_node_set_enabled(&win->border_top->node, false);
        wlr_scene_node_set_enabled(&win->border_bottom->node, false);
        wlr_scene_node_set_enabled(&win->border_left->node, false);
        wlr_scene_node_set_enabled(&win->border_right->node, false);
        wlr_scene_node_set_enabled(&win->focus_tab->node, !fullscreen && focused && b && b->show_focus_tab);
        if (!fullscreen && focused && b && b->show_focus_tab) {
            wlr_scene_rect_set_color(win->focus_tab, b->color_tab);
            wlr_scene_node_set_position(&win->focus_tab->node, 8, -2);
            wlr_scene_node_raise_to_top(&win->focus_tab->node);
        }
        wlr_scene_node_set_position(&win->surface_tree->node, 0, bar_h);
        return;
    }

    float active_col[4];
    if (focused && b->pulse_window_id == win->id && b->pulse_intensity_255 > 0) {
        float k = (float)b->pulse_intensity_255 / 255.0f;
        for (int i = 0; i < 4; i++) {
            active_col[i] = b->color_active[i] + (b->color_tab[i] - b->color_active[i]) * k;
        }
    } else {
        memcpy(active_col, b->color_active, sizeof(active_col));
    }
    const float *col = focused ? active_col : b->color_inactive;

    wlr_scene_node_set_enabled(&win->border_top->node, true);
    wlr_scene_node_set_enabled(&win->border_bottom->node, true);
    wlr_scene_node_set_enabled(&win->border_left->node, true);
    wlr_scene_node_set_enabled(&win->border_right->node, true);

    wlr_scene_rect_set_color(win->border_top, col);
    wlr_scene_rect_set_color(win->border_bottom, col);
    wlr_scene_rect_set_color(win->border_left, col);
    wlr_scene_rect_set_color(win->border_right, col);
    wlr_scene_rect_set_color(win->focus_tab, b->color_tab);

    wlr_scene_node_set_position(&win->border_top->node, 0, 0);
    wlr_scene_rect_set_size(win->border_top, w, bw);

    wlr_scene_node_set_position(&win->border_bottom->node, 0, h > bw ? h - bw : 0);
    wlr_scene_rect_set_size(win->border_bottom, w, bw);

    wlr_scene_node_set_position(&win->border_left->node, 0, bw);
    wlr_scene_rect_set_size(win->border_left, bw, h > 2 * bw ? h - 2 * bw : 1);

    wlr_scene_node_set_position(&win->border_right->node, w > bw ? w - bw : 0, bw);
    wlr_scene_rect_set_size(win->border_right, bw, h > 2 * bw ? h - 2 * bw : 1);

    wlr_scene_node_set_enabled(&win->focus_tab->node, focused && b->show_focus_tab);
    wlr_scene_node_set_position(&win->focus_tab->node, 8, -2);
    wlr_scene_node_raise_to_top(&win->focus_tab->node);

    wlr_scene_node_set_position(&win->surface_tree->node, bw, bw + bar_h);
}

int32_t bloodline_backend_apply_placements(
    bloodline_backend_t *backend,
    const bloodline_placement_t *placements,
    size_t count
) {
    if (!backend) {
        return -1;
    }

    struct bloodline_toplevel *t;
    wl_list_for_each(t, &backend->toplevels, link) {
        wlr_scene_node_set_enabled(&t->frame_tree->node, false);
        if (t->mapped && t->xdg_toplevel->base->initialized && t->last_activated) {
            wlr_xdg_toplevel_set_activated(t->xdg_toplevel, false);
            t->last_activated = false;
        }
    }

    uint64_t new_focused = 0;

    for (size_t i = 0; i < count; i++) {
        const bloodline_placement_t *p = &placements[i];
        struct bloodline_toplevel *win = find_toplevel(backend, p->window_id);
        if (!win || !win->mapped || !win->xdg_toplevel->base->initialized) {
            continue;
        }

        bool is_fs = (p->layer >= 2);
        struct wlr_scene_tree *target_layer = backend->layer_tiled;
        if (p->layer == 1) {
            target_layer = backend->layer_floating;
        } else if (is_fs) {
            target_layer = backend->layer_fullscreen;
        }

        wlr_scene_node_reparent(&win->frame_tree->node, target_layer);
        wlr_scene_node_set_enabled(&win->frame_tree->node, true);
        wlr_scene_node_set_position(&win->frame_tree->node, p->rect.x, p->rect.y);

        int32_t w = (int32_t)p->rect.width;
        int32_t h = (int32_t)p->rect.height;
        win->frame_x = p->rect.x;
        win->frame_y = p->rect.y;
        win->frame_w = w;
        win->frame_h = h;
        update_toplevel_frame(win, w, h, p->focused, is_fs, p->no_bar);

        if (is_fs != win->last_fullscreen) {
            wlr_xdg_toplevel_set_fullscreen(win->xdg_toplevel, is_fs);
            win->last_fullscreen = is_fs;
        }

        int32_t bw = backend->border_px;
        int32_t cw = is_fs ? w : (w > 2 * bw ? w - 2 * bw : w);
        int32_t ch_base = is_fs ? h : (h > 2 * bw ? h - 2 * bw : h);
        int32_t ch = ch_base > win->bar_h ? ch_base - win->bar_h : ch_base;
        if (cw != win->last_w || ch != win->last_h) {
            wlr_xdg_toplevel_set_size(win->xdg_toplevel, cw, ch);
            win->last_w = cw;
            win->last_h = ch;
        }

        if (p->focused) {
            new_focused = win->id;
            wlr_scene_node_raise_to_top(&win->frame_tree->node);
            if (!win->last_activated) {
                wlr_xdg_toplevel_set_activated(win->xdg_toplevel, true);
                win->last_activated = true;
            }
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

static int32_t copy_str_to_buf(const char *src, uint8_t *buf, size_t cap) {
    if (!src || !buf || cap == 0) {
        return 0;
    }
    size_t len = strlen(src);
    if (len > cap) {
        len = cap;
    }
    memcpy(buf, src, len);
    return (int32_t)len;
}

int32_t bloodline_backend_get_window_app_id(
    bloodline_backend_t *backend,
    uint64_t window_id,
    uint8_t *buf,
    size_t cap
) {
    if (!backend) return 0;
    struct bloodline_toplevel *win = find_toplevel(backend, window_id);
    if (!win || !win->xdg_toplevel) return 0;
    return copy_str_to_buf(win->xdg_toplevel->app_id, buf, cap);
}

int32_t bloodline_backend_get_window_title(
    bloodline_backend_t *backend,
    uint64_t window_id,
    uint8_t *buf,
    size_t cap
) {
    if (!backend) return 0;
    struct bloodline_toplevel *win = find_toplevel(backend, window_id);
    if (!win || !win->xdg_toplevel) return 0;
    return copy_str_to_buf(win->xdg_toplevel->title, buf, cap);
}

int32_t bloodline_backend_close_window(bloodline_backend_t *backend, uint64_t window_id) {
    if (!backend) {
        return -1;
    }
    struct bloodline_toplevel *win = find_toplevel(backend, window_id);
    if (!win) {
        return 0;
    }
    wlr_xdg_toplevel_send_close(win->xdg_toplevel);
    return 0;
}

// Parse command string into argv[] without invoking a shell (safe for .desktop Exec entries).
static int parse_argv(char *buf, char **argv, int max_args) {
    int argc = 0;
    char *p = buf;
    while (*p && argc < max_args - 1) {
        while (*p == ' ' || *p == '\t') p++;
        if (!*p) break;
        char quote = 0;
        if (*p == '"' || *p == '\'') {
            quote = *p++;
        }
        argv[argc++] = p;
        char *dst = p;
        while (*p) {
            if (quote) {
                if (*p == '\\' && p[1]) {
                    p++;
                    *dst++ = *p++;
                } else if (*p == quote) {
                    p++;
                    break;
                } else {
                    *dst++ = *p++;
                }
            } else if (*p == ' ' || *p == '\t') {
                p++;
                break;
            } else if (*p == '\\' && p[1]) {
                p++;
                *dst++ = *p++;
            } else {
                *dst++ = *p++;
            }
        }
        *dst = '\0';
    }
    argv[argc] = NULL;
    return argc;
}

int32_t bloodline_backend_spawn_cmd(const uint8_t *cmd, size_t len) {
    if (!cmd || len == 0 || len >= 1024) {
        return -1;
    }
    char buf[1024];
    memcpy(buf, cmd, len);
    buf[len] = '\0';

    char *argv[64];
    int argc = parse_argv(buf, argv, 64);
    if (argc <= 0) {
        return -1;
    }

    pid_t pid = fork();
    if (pid == 0) {
        setsid();
        execvp(argv[0], argv);
        _exit(127);
    }
    return pid > 0 ? 0 : -1;
}

int32_t bloodline_backend_spawn_terminal(void) {
    pid_t pid = fork();
    if (pid == 0) {
        setsid();
        const char *env_term = getenv("TERMINAL");
        if (env_term && env_term[0] != '\0') {
            execlp(env_term, env_term, (char *)NULL);
        }
        /* Prefer Blood-native bterm first, then standard Wayland/X11 terminals */
        const char *terms[] = { "bterm", "foot", "alacritty", "kitty", "ptyxis", "gnome-terminal", "weston-terminal", "xterm", NULL };
        for (int i = 0; terms[i]; i++) {
            execlp(terms[i], terms[i], (char *)NULL);
        }
        _exit(127);
    }
    return pid > 0 ? 0 : -1;
}

int32_t bloodline_backend_spawn_launcher(void) {
    pid_t pid = fork();
    if (pid == 0) {
        setsid();
        /* Prefer Anomaly's Blood-native Vulkan launcher (https://anoma.ly/switchblade/) */
        execlp("switchblade", "switchblade", (char *)NULL);
        /* Fallback to built-in bloodline-launcher in a terminal */
        const char *env_term = getenv("TERMINAL");
        if (env_term && env_term[0] != '\0') {
            execlp(env_term, env_term, "-e", "bloodline-launcher", (char *)NULL);
        }
        const char *terms[] = { "bterm", "foot", "alacritty", "kitty", "xterm", NULL };
        for (int i = 0; terms[i]; i++) {
            execlp(terms[i], terms[i], "-e", "bloodline-launcher", (char *)NULL);
        }
        _exit(127);
    }
    return pid > 0 ? 0 : -1;
}

int32_t bloodline_backend_spawn_in_terminal(const uint8_t *cmd, size_t cmd_len) {
    if (!cmd || cmd_len == 0 || cmd_len >= 512) {
        return -1;
    }
    char prog[512];
    memcpy(prog, cmd, cmd_len);
    prog[cmd_len] = '\0';

    pid_t pid = fork();
    if (pid == 0) {
        setsid();
        const char *env_term = getenv("TERMINAL");
        if (env_term && env_term[0] != '\0') {
            execlp(env_term, env_term, "-e", prog, (char *)NULL);
        }
        const char *terms[] = { "bterm", "foot", "alacritty", "kitty", "xterm", NULL };
        for (int i = 0; terms[i]; i++) {
            execlp(terms[i], terms[i], "-e", prog, (char *)NULL);
        }
        _exit(127);
    }
    return pid > 0 ? 0 : -1;
}

int32_t bloodline_backend_setenv(
    const uint8_t *key,
    size_t key_len,
    const uint8_t *val,
    size_t val_len
) {
    if (!key || key_len == 0 || key_len >= 128 || val_len >= 512) {
        return -1;
    }
    char kbuf[128];
    char vbuf[512];
    memcpy(kbuf, key, key_len);
    kbuf[key_len] = '\0';
    if (val && val_len > 0) {
        memcpy(vbuf, val, val_len);
    }
    vbuf[val_len] = '\0';
    return setenv(kbuf, vbuf, 1);
}

void bloodline_backend_destroy(bloodline_backend_t *backend) {
    if (!backend) {
        return;
    }
    if (backend->ipc_event_source) {
        wl_event_source_remove(backend->ipc_event_source);
        backend->ipc_event_source = NULL;
    }
    if (backend->sigterm_source) {
        wl_event_source_remove(backend->sigterm_source);
        backend->sigterm_source = NULL;
    }
    if (backend->sigint_source) {
        wl_event_source_remove(backend->sigint_source);
        backend->sigint_source = NULL;
    }
    if (backend->ipc_fd >= 0) {
        close(backend->ipc_fd);
        if (backend->ipc_path[0]) {
            unlink(backend->ipc_path);
        }
    }
    if (backend->display) {
        wl_display_destroy_clients(backend->display);
    }

    if (backend->cursor_motion.link.prev) wl_list_remove(&backend->cursor_motion.link);
    if (backend->cursor_motion_absolute.link.prev) wl_list_remove(&backend->cursor_motion_absolute.link);
    if (backend->cursor_button.link.prev) wl_list_remove(&backend->cursor_button.link);
    if (backend->cursor_axis.link.prev) wl_list_remove(&backend->cursor_axis.link);
    if (backend->cursor_frame.link.prev) wl_list_remove(&backend->cursor_frame.link);
    if (backend->new_input.link.prev) wl_list_remove(&backend->new_input.link);
    if (backend->new_output.link.prev) wl_list_remove(&backend->new_output.link);
    if (backend->output_layout_change.link.prev) wl_list_remove(&backend->output_layout_change.link);
    if (backend->new_xdg_toplevel.link.prev) wl_list_remove(&backend->new_xdg_toplevel.link);
    if (backend->new_xdg_popup.link.prev) wl_list_remove(&backend->new_xdg_popup.link);
    if (backend->new_layer_surface.link.prev) wl_list_remove(&backend->new_layer_surface.link);
    if (backend->request_set_shape.link.prev) wl_list_remove(&backend->request_set_shape.link);
    if (backend->request_activate.link.prev) wl_list_remove(&backend->request_activate.link);
    if (backend->new_toplevel_decoration.link.prev) wl_list_remove(&backend->new_toplevel_decoration.link);
    if (backend->request_cursor.link.prev) wl_list_remove(&backend->request_cursor.link);
    if (backend->request_set_selection.link.prev) wl_list_remove(&backend->request_set_selection.link);

    if (backend->cursor_mgr) wlr_xcursor_manager_destroy(backend->cursor_mgr);
    if (backend->cursor) wlr_cursor_destroy(backend->cursor);
    if (backend->allocator) wlr_allocator_destroy(backend->allocator);
    if (backend->renderer) wlr_renderer_destroy(backend->renderer);
    if (backend->wlr_backend) wlr_backend_destroy(backend->wlr_backend);
    if (backend->display) wl_display_destroy(backend->display);
    if (backend->scene) wlr_scene_node_destroy(&backend->scene->tree.node);
    free(backend);
}

/* ==================== Unix Domain Socket IPC ==================== */

int32_t bloodline_ipc_poll_request(
    bloodline_backend_t *backend,
    uint8_t *out_buf,
    size_t cap,
    int32_t *out_client_fd
) {
    if (!backend || backend->ipc_fd < 0 || !out_buf || cap == 0 || !out_client_fd) {
        return 0;
    }
    backend->ipc_pending = false;
    *out_client_fd = -1;
    int cfd = accept4(backend->ipc_fd, NULL, NULL, SOCK_NONBLOCK | SOCK_CLOEXEC);
    if (cfd < 0) {
        return 0;
    }

    // Verify peer UID matches compositor owner
    struct ucred cred;
    socklen_t cred_len = sizeof(cred);
    if (getsockopt(cfd, SOL_SOCKET, SO_PEERCRED, &cred, &cred_len) < 0 || cred.uid != getuid()) {
        close(cfd);
        return 0;
    }

    // Nonblocking event-driven bounded read (uses poll() instead of sleeping)
    size_t total = 0;
    for (int attempt = 0; attempt < 4 && total < cap; attempt++) {
        ssize_t n = recv(cfd, out_buf + total, cap - total, 0);
        if (n > 0) {
            total += (size_t)n;
            if (memchr(out_buf, '\n', total) != NULL) {
                break;
            }
        } else if (n == 0) {
            break;
        } else if (errno == EAGAIN || errno == EWOULDBLOCK) {
            if (total > 0) break;
            struct pollfd pfd = { .fd = cfd, .events = POLLIN };
            if (poll(&pfd, 1, 5) <= 0) break;
        } else {
            close(cfd);
            return 0;
        }
    }

    if (total == 0) {
        close(cfd);
        return 0;
    }
    *out_client_fd = cfd;
    return (int32_t)total;
}

int32_t bloodline_ipc_reply(int32_t client_fd, const uint8_t *data, size_t len) {
    if (client_fd < 0) {
        return -1;
    }
    if (data && len > 0) {
        size_t sent = 0;
        for (int attempt = 0; attempt < 20 && sent < len; attempt++) {
            ssize_t n = send(client_fd, data + sent, len - sent, MSG_NOSIGNAL);
            if (n > 0) {
                sent += (size_t)n;
            } else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
                struct timespec ts = { .tv_sec = 0, .tv_nsec = 1000000 };
                nanosleep(&ts, NULL);
            } else {
                break;
            }
        }
    }
    close(client_fd);
    return 0;
}

int32_t bloodline_ipc_client_send(
    const uint8_t *req,
    size_t req_len,
    uint8_t *resp_buf,
    size_t resp_cap
) {
    if (!req || req_len == 0 || !resp_buf || resp_cap == 0) {
        return -1;
    }
    char path[108];
    const char *explicit_sock = getenv("BLOODLINE_SOCKET");
    if (explicit_sock && explicit_sock[0] && strlen(explicit_sock) < sizeof(path)) {
        memcpy(path, explicit_sock, strlen(explicit_sock) + 1);
    } else {
        const char *wl_disp = getenv("WAYLAND_DISPLAY");
        if (!build_ipc_socket_path(wl_disp ? wl_disp : "wayland-0", path, sizeof(path))) {
            return -1;
        }
    }

    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) {
        return -1;
    }

    struct timeval tv = { .tv_sec = 1, .tv_usec = 0 };
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    if (strlen(path) >= sizeof(addr.sun_path)) {
        close(fd);
        return -1;
    }
    memcpy(addr.sun_path, path, strlen(path) + 1);

    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        close(fd);
        return -1;
    }

    size_t sent = 0;
    while (sent < req_len) {
        ssize_t n = send(fd, req + sent, req_len - sent, MSG_NOSIGNAL);
        if (n <= 0) {
            close(fd);
            return -1;
        }
        sent += (size_t)n;
    }
    shutdown(fd, SHUT_WR);

    size_t total = 0;
    while (total < resp_cap) {
        ssize_t n = recv(fd, resp_buf + total, resp_cap - total, 0);
        if (n <= 0) break;
        total += (size_t)n;
    }
    close(fd);
    return (int32_t)total;
}
