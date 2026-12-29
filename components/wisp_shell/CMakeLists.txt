# wisp_shell: the system shell on the device (MVP spec 6): the pages (Shell), the
# ConversationController that joins the voice chain to the agent, and the
# talk key. It sits between wisp_agent and wisp_app (MVP spec 1.4,
# enforced by tools/check_layering.py).
#
# Self-contained include -- see cmake/wisp_component.cmake's header
# comment.
include(${CMAKE_CURRENT_LIST_DIR}/../../cmake/wisp_component.cmake)

# The current renderer was previously linked as an incremental overlay.
# Selecting it here recompiles the entire component and all public-header
# dependents in one build; never mix old and new DotDockHome/SceneView ABIs.
set(_dotdock_renderer_sources src/dotdock_scene.cpp src/dotdock_home.cpp)
set(_dotdock_renderer_includes include)
if(DOTDOCK_CURRENT_RENDERER)
    set(_dotdock_overlay "${CMAKE_CURRENT_LIST_DIR}/../../dotdock/current-renderer")
    set(_dotdock_renderer_sources
        "${_dotdock_overlay}/dotdock_scene.cpp"
        "${_dotdock_overlay}/dotdock_home.cpp"
        "${_dotdock_overlay}/dotdock_calc.cpp")
    set(_dotdock_renderer_includes "${_dotdock_overlay}/include" include)
endif()

wisp_component(
    NAME wisp_shell
    SRCS ${_dotdock_renderer_sources} src/dotdock_transport.cpp src/dotdock.cpp src/activity.cpp src/conversation.cpp src/talk_key.cpp src/shell.cpp src/home.cpp
         src/gestures.cpp src/mood.cpp src/body_text.cpp src/page_frame.cpp src/history.cpp
         src/scene_list.cpp src/settings_page.cpp src/choice_page.cpp src/scene_recents.cpp
         src/talk_overlay.cpp src/connections_page.cpp
    INCLUDE_DIRS ${_dotdock_renderer_includes}
    REQUIRES wisp_base wisp_os wisp_hal wisp_core wisp_net wisp_voice wisp_admin wisp_ui wisp_scene
             wisp_agent
)

if(ESP_PLATFORM)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE WISP_DOTDOCK=1)
else()
    target_compile_definitions(wisp_shell PRIVATE WISP_DOTDOCK=1)
endif()

if(ESP_PLATFORM AND DOTDOCK_PHYSICAL_USB_BENCH)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE DOTDOCK_PHYSICAL_USB_BENCH=1)
endif()

if(DOTDOCK_CURRENT_RENDERER)
    if(ESP_PLATFORM)
        target_compile_definitions(${COMPONENT_LIB} PRIVATE WISP_DOTDOCK_CURRENT_RENDERER=1)
    else()
        target_compile_definitions(wisp_shell PRIVATE WISP_DOTDOCK_CURRENT_RENDERER=1)
    endif()
endif()

if(ESP_PLATFORM AND DOTDOCK_APPLIANCE_PAIRING_QA)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE DOTDOCK_APPLIANCE_PAIRING_QA=1)
endif()

if(ESP_PLATFORM AND DOTDOCK_APPLIANCE_DURABLE)
    # Only the native renderer, not unrelated Wisp Lua/runtime code, gets O2.
    set_source_files_properties(${_dotdock_renderer_sources} PROPERTIES COMPILE_OPTIONS -O2)
    target_compile_definitions(${COMPONENT_LIB} PUBLIC DOTDOCK_APPLIANCE_DURABLE=1)
    if(NOT DOTDOCK_OTA_REPO STREQUAL "")
        target_compile_definitions(${COMPONENT_LIB} PRIVATE DOTDOCK_SETUP_GUIDE_URL="https://github.com/${DOTDOCK_OTA_REPO}/blob/main/docs/DOT-AGENT-SETUP.md")
    endif()
endif()
