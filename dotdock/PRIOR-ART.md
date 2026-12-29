# Reference review, no code reuse

Read upstream documentation only; no repository clone, install, third-party source copy or credential provisioning.

- [usedhonda/dots-device](https://github.com/usedhonda/dots-device): repository declares MIT. Its README describes small connection indicators, character interaction, direct outbound Secure MCP Tunnel polling plus MCP Events, durable touch-answer/receipt IDs. It explicitly separates accepted events from a Dot response, consistent with DotDock's queued/ready separation. Different landscape ESP32-C6 board, no microphone; no compatibility assumption.
- [rsms/esp32-dot](https://github.com/rsms/esp32-dot): README describes cards, stable option IDs, durable bridge queues and a Mac host. License was not established from the viewed README; do not reuse code without resolving it.
- [uezo/dots-bridge](https://github.com/uezo/dots-bridge): repository declares MIT and describes an asynchronous HTTP/MCP Events bridge. Reference for separating delivery from response, not an installed dependency.
- [leopardcodeai/muse-esp32-screen](https://github.com/leopardcodeai/muse-esp32-screen): tool access to the repository/README failed; its design and license were not independently verified here. No reuse.

Direct tunnel remains an optional provider candidate for separate official-platform and credential review. Project claims are not live interoperability/security proof. Wisp remains the implementation baseline and original Apache-2.0/third-party notices remain intact.
