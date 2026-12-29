# Physical board performance triage

Use only when the owner has a physical board and has selected the correct USB serial port. This tool never opens a port, flashes a device, submits a request, or logs credentials. It parses the existing firmware's numeric WISP_PERF telemetry from the owner's captured serial log.

1. Boot the board-matching firmware. Observe its normal serial console using the verified port, for example `idf.py -p <PORT> monitor` after activating the matched ESP-IDF environment. Do not issue erase, flash or reset commands from a diagnosis.
2. Capture at least 12 diagnostic samples (~60 seconds) at idle, then again while scrolling, switching themes, replacing large views, and (only after authenticated hardware integration) recording and playing audio with network reconnection. Save logs privately.
3. Run `python dotdock/hardware-qa/perf_report.py idle.log --mode idle` and `python dotdock/hardware-qa/perf_report.py exercise.log --mode exercise`. The script emits only aggregate numeric results: lower observed internal/large heap, delta, UI handler wall-time share, flush duration, FPS, and frame-counter resets. It exits nonzero for incomplete/invalid data or sampled floor violations.
4. Check `mem` and `diag` separately: internal largest block, minimum-ever heap, task stack low-water marks, PSRAM fallback and watchdog/reset behavior. Do not mistake sampled floors or `WISP_PERF cpu` (UI-handler wall time including blocking flush) for total CPU or a complete release sign-off. Local render first-paint and real end-to-end voice latency need separate instrumented tests.

The script uses provisional upstream 60 KiB idle / 40 KiB exercised internal free floors. These are not validated release limits for this board. The script deliberately treats missing/zero or malformed diagnostic output as incomplete, never as a successful run.

Offline unit tests (synthetic) are `cd dotdock/hardware-qa && python -m unittest -v test_perf_report.py`. Six tests cover valid/low samples, continuity, incomplete data, malformed values, and ignoring unrelated or private extra fields.
