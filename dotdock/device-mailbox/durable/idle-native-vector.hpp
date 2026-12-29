#pragma once
// Independent fixed synthetic Node HKDF/HMAC/AES vector; no live data.
inline constexpr auto idle_vector_raw=R"DD({"version":1,"cards":[{"id":"0123456789abcdef","kind":"metric","metric":"open-user-actions","observed_ms":1798399999000,"expires_ms":1798400120000,"value":0}]})DD";
inline constexpr auto idle_vector_aad=R"DD(["dotdock/idle/v1","https://fixture-only.chatgpt.site","0202020202020202020202020202020202020202020202020202020202020202","01010101010101010101010101010101",3,"abababababababababababababababab",1,1798400000000,1798400120000])DD";
inline constexpr auto idle_vector_wire=R"DD(["dotdock/idle/v1","https://fixture-only.chatgpt.site","0202020202020202020202020202020202020202020202020202020202020202","01010101010101010101010101010101",3,"abababababababababababababababab",1,1798400000000,1798400120000,"535353535353535353535353","a2f7a3bd168be770a0ec4817f8fe2452453d20708e2f49216710c6c580edc69cf554d35ef751caf75005283cd05f62eabaf4af3429f28db5880d4de8757390a59d28c059509d3ee07ad772a8a43ecef97a91402c383afd2977787286e1a1ec1c21c28b16d4f56529a4cee7f5772852f98fdf6ab268cce23cea2f616e43e0c324a7b78bcfb7c7051711be809ba1ef81cd8e11783d47e7ace398e080983e0e52","aacffd71968877fca8f169be362838c8"])DD";
inline constexpr auto idle_vector_requestProof=R"DD(f697394c52f7c49d08a55433f0c0a39e932271022b00807828a0c0a8ba23f129)DD";
inline constexpr auto idle_vector_responseProof=R"DD(4e25d9f3cb7ce90d545339a57e42078ef71702a8518f3725ef20c90fb514b933)DD";
inline constexpr auto idle_vector_key=R"DD(f5231f82c973a3fa21393b3266348abd88cc817f335c4a69e4f797d7a7aa78b3)DD";
