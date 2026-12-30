#ifndef BLOODWM_BRIDGE_H
#define BLOODWM_BRIDGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Mirrors `bloodwm.types.Rect` (@repr(C))
typedef struct {
    int32_t x;
    int32_t y;
    uint32_t width;
    uint32_t height;
} bloodwm_rect_t;

// Mirrors `bloodwm.types.Placement` (@repr(C))
typedef struct {
    uint64_t window_id;
    bloodwm_rect_t rect;
    uint8_t layer; // 0 = tiled, 1 = floating, 2 = fullscreen
    bool focused;
} bloodwm_placement_t;

// Mirrors `bloodwm.types.CompositorEvent` (@repr(C))
typedef struct {
    uint32_t kind;
    uint64_t id;
    int32_t a;
    int32_t b;
    int32_t c;
    int32_t d;
} bloodwm_event_t;

typedef struct bloodwm_backend bloodwm_backend_t;

// Lifecycle & event loop entry points for the Wayland/wlroots compositor shim.
bloodwm_backend_t *bloodwm_backend_create(void);
int32_t bloodwm_backend_poll_event(bloodwm_backend_t *backend, bloodwm_event_t *out_event, int32_t timeout_ms);
int32_t bloodwm_backend_apply_placements(
    bloodwm_backend_t *backend,
    const bloodwm_placement_t *placements,
    size_t count
);
int32_t bloodwm_backend_close_window(bloodwm_backend_t *backend, uint64_t window_id);
int32_t bloodwm_backend_spawn_terminal(void);
void bloodwm_backend_destroy(bloodwm_backend_t *backend);

#endif
