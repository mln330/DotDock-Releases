#pragma once
// Synthetic test presentation only. Never used by production firmware.
namespace wisp::shell::dotdock::fixture {
inline constexpr auto display_name = "NOVA";
}

namespace wisp::shell::dotdock::fixture {
inline constexpr auto scene =
    R"SCENE({"version":1,"view_id":"sample-materials","title":"SAMPLE: Material planner","nodes":[{"type":"grid","columns":2,"children":[{"type":"metric","label":"PLA remaining","value":380,"unit":"g"},{"type":"metric","label":"PETG remaining","value":210,"unit":"g"}]},{"type":"card","title":"Blue spool","children":[{"type":"progress","label":"72% remaining","value":72,"max":100}]},{"type":"button","label":"Show refill notes","action":"toggle-details","details":[{"type":"text","text":"Sample plan: refill PLA on Friday. Check spool labels before your next print."}]},{"type":"chart","label":"Material used this week","points":[{"label":"Mon","value":30},{"label":"Tue","value":68},{"label":"Wed","value":48}]}]})SCENE";
}
