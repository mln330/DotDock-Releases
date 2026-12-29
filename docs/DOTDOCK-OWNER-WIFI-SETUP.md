# First-boot Wi-Fi setup (physical ES3C35P)
Select `DOTDOCK_CURRENT_RENDERER=ON`, `DOTDOCK_APPLIANCE_WIFI=ON`,
`DOTDOCK_PHYSICAL_USB_BENCH=OFF` for the physical target. This is a
local onboarding candidate, not the public LAN bench or the automatic
Dot account transport. Never flash it on the Heltec spare.

1. Plug in the completed appliance using USB-C power.
2. On first boot, the appliance defaults to English without changing an existing language choice. Tap **Set up Wi-Fi** on the DotDock Home page. If already connected,
   select Setup, then Wi-Fi to change networks.
3. The existing Wisp network picker scans 2.4 GHz networks. Tap the
   network, enter its password on the touch keyboard, and connect.
4. Wait for the device's actual connected status, then choose
   **Return to DotDock**. On later boots the existing Wi-Fi service
   loads and retries owner-saved networks. No PC or firmware change
   is required. Forget/change a network from the same picker.

The network picker and persistence are Wisp's existing implementations.
The device's Wi-Fi status is distinct from Dot account authorization;
joining Wi-Fi never grants account access. The appliance candidate
disables the inbound admin HTTP/captive portal, local command console, and
OTA HTTP service. Outbound networking and time sync remain enabled;
no Dot account credentials or service-wide bearer are configured.
A separately scoped, revocable, authenticated Dot pairing path is still
required before private status or voice can be enabled. Do not set up
port forwarding or ship another person's credentials.

Wisp currently persists Wi-Fi settings locally in its system storage,
including the password; this is not a claim of hardware-encrypted storage.
The product must not include the builder's Wi-Fi or account details.
Before handing it over, verify a clean setup, enter a dedicated test
network only, check reboot reconnect, wrong-password recovery, change/
forget and offline behavior, then remove that test network. Physical
flash encryption/eFuse changes are outside this candidate.
