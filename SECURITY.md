# Security Policy

## Security Model

As a Wayland compositor, `bloodline` runs with access to user input devices, display surfaces, and session processes. Key hardening invariants:

- **Private IPC socket:** `$XDG_RUNTIME_DIR/bloodline/<display>.sock` is created in a `0700` directory with `0600` socket permissions, `accept4(SOCK_NONBLOCK | SOCK_CLOEXEC)`, and `SO_PEERCRED` peer UID validation.
- **No shell interpolation:** Process spawning in `bloodline` and `bloodline-launcher` uses direct `execvp` argument splitting rather than `/bin/sh -c`.
- **Redacted traces:** Decision traces redact window titles by default so sensitive browser or document titles are not leaked in logs or bug reports.
- **Compile-time ABI assertions:** `@repr(C)` structs shared between Blood and `c/bridge.c` are guarded by `_Static_assert` size and offset checks.

## Reporting a Vulnerability

If you discover a security vulnerability (such as an IPC privilege bypass, compositor crash via untrusted Wayland client input, or command injection), please **do not** open a public issue.

Instead, report it via GitHub Security Advisories on this repository so it can be fixed before public disclosure.
