#pragma once
#include "native-psa.hpp"
#include "psa/crypto.h"
namespace ddmail {
// Human enrollment only; request freshness and active transport remain unchanged.
inline constexpr uint64_t PairingOfferTtlMs=300000;
struct PairingOffer { std::string pairId,devicePublicKey; uint64_t expires=0; };
struct PairingResponse { std::string pairId,devicePublicKey,serverPublicKey,ownerScope; uint64_t expires=0; };
struct PairingSecrets {
    Key reader{},writer{},status{};std::string pairId,ownerScope,transcriptHash,code;
    PairingSecrets()=default;PairingSecrets(const PairingSecrets&)=delete;PairingSecrets& operator=(const PairingSecrets&)=delete;
    ~PairingSecrets(){clear();}
    void clear(){wipe(reader);wipe(writer);wipe(status);pairId.clear();ownerScope.clear();transcriptHash.clear();code.clear();}
};
class PairingEphemeral {
    psa_key_id_t handle_=0;PairingOffer offer_{};
public:
    PairingEphemeral()=default;~PairingEphemeral(){cancel();}
    PairingEphemeral(const PairingEphemeral&)=delete;PairingEphemeral& operator=(const PairingEphemeral&)=delete;
    bool begin(uint64_t now,PairingOffer& offer);
    bool accept(const PairingResponse& response,uint64_t now,PairingSecrets& secrets);
    void cancel();
};
bool derivePairing(std::span<const uint8_t,32> shared,const PairingResponse&,PairingSecrets&);
// Invoke only after a physical user confirms the on-device comparison code.
bool pairingDeviceProof(const PairingSecrets&,std::string_view confirmedCode,std::string& proof);
bool pairingPhaseProof(const PairingSecrets&,uint64_t now,std::string_view nonce,std::string& proof);
}
