#pragma once
#include "native-envelope.hpp"
namespace ddmail {
bool psa_decipher(std::span<const uint8_t,32>,std::span<const uint8_t,12>,std::string_view,
                  std::span<const uint8_t>,std::span<const uint8_t,16>,std::span<uint8_t>,size_t&);
bool psa_hmac(std::span<const uint8_t,32>,std::string_view,std::array<uint8_t,32>&);
}
