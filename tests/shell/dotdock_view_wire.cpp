#include <iostream>
#include <iterator>

#include "wisp/shell/dotdock_scene.hpp"
int main() {
    std::string data((std::istreambuf_iterator<char>(std::cin)), {});
    auto result = wisp::shell::dotdock::validate_scene(data);
    if (!result) return 2;
    std::cout << "accepted\n";
}
