# Contributing to bloodline

Thank you for your interest in contributing to **bloodline**!

## Architectural Rule

All window management policy, layouts, workspace transitions, rules, animation math, config parsing, IPC serialization, and decision traces belong in **pure Blood** (`*.blood`).
The C bridge (`c/bridge.h`, `c/bridge.c`) is strictly a thin hardware, Wayland protocol, and `wlroots-0.20` scene-graph layer.

## Development Setup (Fedora)

```bash
sudo dnf install clang lld wlroots-devel wayland-protocols-devel
curl -fsSL https://blood-lang.org/install.sh | sh
export PATH="$HOME/.blood/bin:$PATH"
```

## Verification Checklist

Before opening a pull request, run:

```bash
make all
```

This executes:
1. `blood check` — full type and effect checking
2. `blood lint` — must report **0 lint findings**
3. `blood test --engine vm --skip-tag native` — pure Blood VM unit & `pkg/verify` property tests
4. `blood test` — native test suite including FFI ABI checks
5. `make build` — builds all 5 binaries (`bloodline`, `blctl`, `bloodline-launcher`, `bloodline-files`, `bloodline-bar`)

For compositor changes, also run the headless smoke test:

```bash
make smoke
```

## Pull Request Guidelines

- Keep PRs focused on a single feature, fix, or refactor.
- Add or update unit tests in `wm_tests.blood` or property tests in `verify_tests.blood`.
- If you change any `@repr(C)` struct in `types.blood`, update the matching struct and `_Static_assert` checks in `c/bridge.h` and `c/bridge.c`.
- Follow the Obsidian & Crimson visual tokens in [BRAND.md](BRAND.md) for any UI or site changes.
