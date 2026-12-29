#pragma once
// PUBLIC fixed synthetic vector; never a device credential.
namespace ddmail_qa {
inline constexpr char box[]="99999999999999999999999999999999";
inline constexpr char key[]="4dc65ef18f9539b30183b2455a6ebc8113bf08a43fc7af1d37df20728c70e176";
inline constexpr char wire[]=R"DD([1,"99999999999999999999999999999999",1,1800000000000,1800000060000,"874f9476a2467974eb998b06","82de7d6cea30d26310ca29b9213e1fa317bff8a41546cb3fe00305f003c3807e3a52f99c66","21f7fe87ecf808ca7bee33e6800c428c"])DD";
inline constexpr char raw[]=R"DD({"notice":"synthetic crypto fixture"})DD";
}
