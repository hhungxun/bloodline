#ifndef BLOODLINE_BRIDGE_H
#define BLOODLINE_BRIDGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Mirrors `bloodline.types.Rect` (@repr(C))
typedef struct {
    int32_t x;
    int32_t y;
    uint32_t width;
    uint32_t height;
} bloodline_rect_t;

// Mirrors `bloodline.types.Placement` (@repr(C))
typedef struct {
    uint64_t window_id;
    bloodline_rect_t rect;
    uint8_t layer; // 0 = tiled, 1 = floating, 2 = fullscreen
    bool focused;
    bool no_bar;
} bloodline_placement_t;

// Mirrors `bloodline.types.CompositorEvent` (@repr(C))
typedef struct {
    uint32_t kind;
    uint64_t id;
    int32_t a;
    int32_t b;
    int32_t c;
    int32_t d;
} bloodline_event_t;

typedef struct bloodline_backend bloodline_backend_t;

// Compositor lifecycle & event loop
bloodline_backend_t *bloodline_backend_create(void);
int32_t bloodline_backend_poll_event(bloodline_backend_t *backend, bloodline_event_t *out_event, int32_t timeout_ms);
int32_t bloodline_backend_apply_placements(
    bloodline_backend_t *backend,
    const bloodline_placement_t *placements,
    size_t count
);
void bloodline_backend_set_visuals(
    bloodline_backend_t *backend,
    uint32_t border_px,
    uint32_t active_rgba,
    uint32_t inactive_rgba,
    uint32_t tab_rgba,
    bool show_focus_tab
);
void bloodline_backend_set_pulse(
    bloodline_backend_t *backend,
    uint64_t window_id,
    uint32_t intensity_255
);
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
);
void bloodline_backend_clear_bar_buttons(bloodline_backend_t *backend);
void bloodline_backend_add_bar_button(
    bloodline_backend_t *backend,
    uint32_t color_rgba,
    uint32_t size,
    const uint8_t *action,
    size_t action_len
);
int32_t bloodline_backend_get_window_app_id(
    bloodline_backend_t *backend,
    uint64_t window_id,
    uint8_t *buf,
    size_t cap
);
int32_t bloodline_backend_get_window_title(
    bloodline_backend_t *backend,
    uint64_t window_id,
    uint8_t *buf,
    size_t cap
);
int32_t bloodline_backend_close_window(bloodline_backend_t *backend, uint64_t window_id);
int32_t bloodline_backend_spawn_cmd(const uint8_t *cmd, size_t len);
int32_t bloodline_backend_spawn_terminal(void);
int32_t bloodline_backend_spawn_launcher(void);
int32_t bloodline_backend_spawn_in_terminal(const uint8_t *cmd, size_t len);
int32_t bloodline_backend_setenv(const uint8_t *key, size_t key_len, const uint8_t *val, size_t val_len);
void bloodline_backend_destroy(bloodline_backend_t *backend);

// Unix domain socket IPC (server side inside compositor + client side for blctl/bar)
int32_t bloodline_ipc_poll_request(
    bloodline_backend_t *backend,
    uint8_t *out_buf,
    size_t cap,
    int32_t *out_client_fd
);
int32_t bloodline_ipc_reply(int32_t client_fd, const uint8_t *data, size_t len);
int32_t bloodline_ipc_client_send(
    const uint8_t *req,
    size_t req_len,
    uint8_t *resp_buf,
    size_t resp_cap
);

#endif
