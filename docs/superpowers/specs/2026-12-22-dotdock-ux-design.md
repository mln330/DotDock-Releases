# DotDock appliance UX and extensibility

The project owner explicitly requested a complete native UX redesign after the terminal-like Day 1 demo, followed by portable configuration and genuinely new Dot-composed views. This authorized execution supersedes Day 1 presentation only; preserve checkpoint/dotdock-day1 and plain Wisp.

320x480 native: graphite/teal/warm accents, expressive geometric avatar, 16px body and 24/32/48 hierarchy, sample clock/date, subtle Demo pill, 60px Ask control, one-line 52px Home/Apps/Inbox/Setup controls. Private reveal stays explicit; microphone and live Dot remain disabled. Production identity Dot; NOVA only fixture. Local print-cost/timer remain distinct from generated data views.

Bounded ViewSpec v1 is a generative composition language, not executable code: heading/text/metric/progress/chart/list/grid/card/button(toggle-details). Actual native renderer and local state; long content scrolls while nav remains visible. No URLs, HTML/JS/Lua, external actions or arbitrary math expressions. Reject unknown or excessive specs. Generic numeric input and AppSpec installation are future work, not demonstrated by the local hardcoded cost utility.

Provider v1 is independent from display identity. Runtime pairing, owner/generation, secure native credential storage and revocation are release gates. Own-account setup recipe is documented as planned. Third-party device projects are reference only; no code copied or credentials provisioned.
