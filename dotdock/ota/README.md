# DotDock signed Wi-Fi OTA

Native protected LCD appliance only; no inbound LAN listener, phone, account
token, Site changes, or separate hosting service. The existing secure app
slots are 0x20000 and 0x4A0000 (0x480000 bytes each). GitHub holds release
assets and optionally generic source, never private keys. Development, settings and account link
records are **not** included in release assets.

## One-time bootstrap

The present signed panel has no OTA client. A one-time signed, encrypted
app-only install (the existing verified owner recovery procedure, not another
eFuse/bootloader/partition write) enables it. Keep both prior known-good
encrypted recovery images outside the updater. A native build with no feed or
public key stays unconfigured and makes no network calls. Explicit version
numbering is independent of the upstream Wisp version:

- `-DDOTDOCK_RELEASE_SEQUENCE=1`
- `-DDOTDOCK_RELEASE_VERSION=1.0.0` (app-desc exact value `dd1-1.0.0`)
- `-DDOTDOCK_OTA_REPO=<approved-public-release-owner/name>`
- `-DDOTDOCK_OTA_FALLBACK_REPO=<optional-second-exact-repo>`
- `-DDOTDOCK_OTA_PUBLIC_KEY=<path-to-RSA-3072-SPKI-public-PEM>`

Use the already commissioned secure boot, flash encryption, dedicated HMAC
root, encrypted storage and rollback config. The new manifest public key
may be separate from the image-signing key. Keep its RSA3072 private key in
the owner's protected local signing process; never send a private key to
GitHub, a cloud worker, or a firmware build. The expected public key format
is exactly one PEM SPKI block `-----BEGIN PUBLIC KEY-----`, max 1 KiB. The
loader validates 3072-bit RSA and the signature algorithm at runtime.

Use an explicitly approved public source-and-release or separate release
repository. GitHub release archives include the release repository's source
snapshot. Never publish private or unaudited history. The updater may
provision a second exact, distinct GitHub release feed at build time; no
arbitrary runtime URL, account credential or private key is accepted.
Release tooling requires explicit completed source-history confirmation for
the conventional source feed and verifies the exact destination is already
PUBLIC and not a fork. Never change visibility as part of release packaging.
Generic firmware must use runtime account Site provisioning; inspect build
inputs and binary before publication. The release tool rejects owner-specific
`*.chatgpt.site` URLs and suspected private PEM. Retain Apache and third-party
notices with public firmware.

## Update path

Setup → Software update → Check GitHub now performs a manual check.
Auto-check defaults On and is saved in encrypted local NVS. It checks after
an initial 60-second startup grace once trusted Wi-Fi/time are available,
then every six hours (30-minute retry after failure). Disable it at any time
in Software update. Both forms are manifest-only checks in a separate
bounded low-priority task, and are cancelled when microphone capture or
other protected account transitions begin. The main screen continues to work.
A signed newer version displays a tappable Home banner; Not now dismisses
that exact sequence persistently but leaves the update installable in
Settings. A higher sequence can prompt again. **No automatic install.**

The device uses normal saved Wi-Fi plus verified network time and ESP
certificate bundle; TLS hostname verification remains enabled. It GETs only
the configured primary GitHub repo (or independently configured exact
fallback if primary fails or has no newer signed version)
`/releases/latest/download/dotdock.manifest` and allows at most four HTTPS
redirects to exact selected GitHub release paths/asset CDN hosts. Manifest
feed must exactly match the repository fetched; install uses that signed
feed, never cross-repo redirects. No credentials, device ID, Wi-Fi settings
or owner data in the request or release assets.

Canonical single-manifest format (ASCII/LF/newline at end, fixed order):

```
DOTDOCK-OTA-1
board=lcdwiki_es3c35p
feed=owner/DotDock-Releases
sequence=2
version=dd2-1.0.1
size=<decimal size of final SIGNED app>
sha256=<64 lowercase hex of final SIGNED app>
signature=<768 lowercase hex, RSA3072 PKCS#1 v1.5 SHA-256>
```

The signature covers all bytes through the sha256 line's LF, so feed, board,
sequence, descriptor version, size and digest are authenticated. The image
download path uses exact release tag `dotdock-ota-2` and asset
`dotdock-esp32s3.bin`. Validate manifest, sequence > both running descriptor
and highest accepted software sequence, and size <= app slot. A successful
check never installs: exact version is shown and native Install tap required.
A manual Cancel is possible until boot selection.

During explicit installation, the existing durable worker holds network/screen/CPU wakelocks and defers installation during voice or pairing. No network or flash on the LVGL thread. Image
header matches physical board/project/chip and exact version before erase;
download is streamed into the **inactive** app slot via the existing flash
worker, max 4 KiB per chunk, bounded bytes and time. Reject missing/surplus
bytes, compression, SHA mismatch and all validation failures. The release
asset is a regular secure-boot-signed plaintext application container, **not
the chip-specific pre-encrypted ROM ciphertext**. ESP-IDF encrypts writes
using the hardware flash key and independently validates application signature
against secure boot before boot partition is changed.

OTA rollback configuration is already enabled. Before any install, running
slot must have a valid OTA record and be the selected slot. On first new boot
the application checks protected hardware/layout, UI full-panel-frame health,
readable protected link storage, exact expected link presence and saved-network
count (only bounded counts/presence, no credentials are copied). A USB
bootstrap with absent OTA data establishes metadata only for its already
running verified slot, never an alternate. A distinct bootstrap marker handles
power interruption between same-slot metadata setup and mark-valid. Only
a healthy boot is marked valid, after
which highest accepted sequence is committed in encrypted NVS. A pending
boot that fails these checks attempts rollback; power interruption before
validation rolls back at next boot. No eFuse-based antirollback or fuse
burning; the software floor prevents normal network downgrade, not an
owner-authorized offline ROM recovery. The inactive previous app is replaced
in a two-slot system; independent owner recovery backup remains necessary.

## Owner-operated release steps

Use installed IDF Python (which already has espsecure and cryptography).
Build generic reviewed image with sequence 2/version 1.0.1, obtain its
secure-boot-signed normal application binary using the existing protected
owner signing workflow. Never upload the unsigned image, per-device
ciphertext, bootloader, full flash dump, owner data, settings or keys.

```sh
python tools/dotdock_ota_release.py prepare --repo OWNER/DotDock-Releases \
  --image signed-wisp.bin --boot-public boot-public.pem --generic-reviewed \
  --output manifest-body.txt
```

Sign manifest-body.txt using the locally protected dedicated release-manifest
RSA3072 private key, e.g. .NET RSA.SignData with HashAlgorithmName.SHA256 and
RSASignaturePadding.Pkcs1. Produce raw 384-byte detached manifest.sig; do not
serialize the private key or copy it to the build. Then:

```sh
python tools/dotdock_ota_release.py pack --repo OWNER/DotDock-Releases \
  --image signed-wisp.bin --boot-public boot-public.pem \
  --manifest-public ota-public.pem --body manifest-body.txt --signature manifest.sig \
  --generic-reviewed --output release-2
python tools/dotdock_ota_release.py verify --repo OWNER/DotDock-Releases \
  --package release-2 --boot-public boot-public.pem --manifest-public ota-public.pem
```

Package includes only generic signed binary, signed manifest, two license
notices and checksums. Operator reviews the exact public destination and
authorizes release after physical acceptance. Owner-authenticated local
GitHub CLI (never device token) stages a draft:

```sh
python tools/dotdock_ota_release.py stage --repo OWNER/DotDock-Releases \
  --confirm-public-release-repo OWNER/DotDock-Releases --package release-2 \
  --boot-public boot-public.pem --manifest-public ota-public.pem
```

Stage independently verifies repository is exact, public, and not a fork,
uploads as draft, downloads exact assets to verify all bytes. Explicit
`publish` command with the same arguments revalidates the draft, rejects
non-increasing published sequence and only then marks it latest. Never create
a repo, change visibility, push source or automate signing in a public action.

## Physical release acceptance checklist (not yet performed)

1. Build/import public-key-only bootstrap; verify signed bytes and install
   app-only with owner protection; physical screen, pairing and Wi-Fi survive.
2. Verify Settings version, manual and automatic Check behavior with no
   release/invalid manifest (no flash write; current app remains); verify
   toggle persists, Home banner opens Software update, Not now persists, and
   foreground audio/touch remain responsive during background checks.
3. Publish approved generic signed test update from higher sequence. Check
   only, then install with user consent; progress and signed boot in opposite
   slot; verify real panel version, live report, local touch, onboard voice,
   and existing Wi-Fi and pairing without reconfiguration.
4. Reset, reconnect power, check again; same or lower sequence must be denied.
5. Tamper manifest / wrong model / wrong feed / hash / signature / truncated
   download; current slot/records must remain. Test cancel and interruption
   only with safe recovery available and supervised physical acceptance.
6. Verify pending-boot rollback by an intentionally non-working **separate
   QA unit** (or explicitly authorized recoverable procedure); never
   deliberately brick the gift unit. Owner offline backup remains verified.

Official sources: [ESP-IDF OTA rollback](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/api-reference/system/ota.html),
[GitHub direct release-asset links](https://docs.github.com/en/repositories/releasing-projects-on-github/linking-to-releases),
[GitHub releases and source archives](https://docs.github.com/en/repositories/releasing-projects-on-github/about-releases),
[GitHub CLI draft releases](https://cli.github.com/manual/gh_release_create).

## Release notes for Dots

Include a **Dot-side changes** section in every release: compatible gateway and schema, migrations in order, event/worker/refresh changes, newly requested data scopes and consents, and verification steps (or explicitly state none). User setup starts with [the Dot agent guide](../../docs/DOT-AGENT-SETUP.md). Release notes are informational; they do not grant new permissions or authorize arbitrary agent actions.
