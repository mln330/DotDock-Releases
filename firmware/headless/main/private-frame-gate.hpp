#pragma once
#include <atomic>
// Only a verified private-mode commissioning path can arm this gate. Once
// armed, public LAN and USB pixels must remain disabled until reboot. No
// downgrade transition can re-expose a retained private scene/frame.
class PrivateFrameGate {
 std::atomic<bool> private_{false};
 public:
 bool enter(bool verifiedLink,bool protectedStorage,bool ownerConsent,bool secureViewer){if(!verifiedLink||!protectedStorage||!ownerConsent||!secureViewer)return false;private_.store(true,std::memory_order_release);return true;}
 bool privateMode()const{return private_.load(std::memory_order_acquire);}
 bool publicPixels()const{return !privateMode();}
};
