## Summary
- What changed and why?

## Verification
- [ ] `blood check` passes
- [ ] `blood lint` reports 0 findings
- [ ] `blood test --engine vm --skip-tag native` passes
- [ ] `blood test` (native) passes
- [ ] `make build` builds all 5 binaries cleanly
- [ ] `make smoke` headless Wayland + IPC smoke test passes (if compositor/IPC changed)
