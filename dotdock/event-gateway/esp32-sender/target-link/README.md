# ESP32-S3 transport-only target link

**Never flash this fixture.** No real callback, provider, account data, or
runtime/hardware test. This build exercises the actual ESP-IDF target linker
for the exact transport source, not the full DotDock application. The
hostname mismatch in the fixture deliberately stops before socket creation.

Reproduce with official ESP-IDF v6.0.3 (git commit
76f5dedd9950a3012fee8fb7d5586df21fc67802, all recursive submodules verified),
tools installed for esp32s3, GCC 15.2.0 (esp-15.2.0_20251204), CMake 3.31.6,
Ninja 1.13.2. In an isolated new worktree, activate SDK, set the absolute
sender source path and run:
```sh
export DOTDOCK_SENDER_DIR="$PWD/dotdock/event-gateway/esp32-sender"
cd "$DOTDOCK_SENDER_DIR/target-link"
idf.py set-target esp32s3
idf.py build
xtensa-esp32s3-elf-nm -S --size-sort build/dotdock_transport_link.elf | grep ' dd_'
```

Build and incremental reconfiguration passed against DotDock source
36bfe194fa985f9708089e35468ac989c625a92b. Both builds after adding the
response-parser reference matched: app 520,976 bytes, SHA-256
e5bf905c369a5109d5565898bd16e1f6d185efa56c3e2128bac49c7f31a87946,
ELF ba07a0b23cd91daa7b37fe4ad0ead355f8f2d46928107e4442ece73cafb7a42b.
These hashes are evidence from the isolated build paths, not a
reproducibility guarantee across other directories and timestamps.
Full certificate bundle enabled. Linked symbol sizes in bytes:
dd_public_ipv4 48, dd_select_pin 80, dd_esp_open_pinned_tls 251,
dd_callback_hostname 270, dd_make_signed_post 306, dd_read_response 674.

Actual full-firmware size delta, RAM/CPU, DNS deadline behavior, native HTTP
I/O, provider TLS handshake, owner binding, and physical acceptance remain
unverified. These results do not allow the voice feature to be activated.
