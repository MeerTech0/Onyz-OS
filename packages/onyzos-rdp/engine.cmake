# The Remote Desktop engine, shared by Windows mode's window client
# (onyzos-rdp) and the Remote app (onyzos-remote): the FreeRDP connection
# and its graphics pipeline, clipboard, sound and drives, reconnecting,
# keyboard layout and input, and the whole-desktop session.
#
# include() it from either package; it adds the static library
# onyzos-rdp-engine, with its headers on the include path.

set(ONYZOS_RDP_ENGINE_DIR ${CMAKE_CURRENT_LIST_DIR})

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Network)
find_package(PkgConfig REQUIRED)
# 3.32 is the first FreeRDP that drew RemoteApp windows properly on Onyz OS
# hardware; 3.15 drew only the first frame of each window.
pkg_check_modules(FREERDP REQUIRED IMPORTED_TARGET freerdp3>=3.32 freerdp-client3>=3.32 winpr3>=3.32)

add_library(onyzos-rdp-engine STATIC
    ${ONYZOS_RDP_ENGINE_DIR}/src/client.cpp ${ONYZOS_RDP_ENGINE_DIR}/src/client.h
    ${ONYZOS_RDP_ENGINE_DIR}/src/clipboard.cpp ${ONYZOS_RDP_ENGINE_DIR}/src/clipboard.h
    ${ONYZOS_RDP_ENGINE_DIR}/src/keymap.cpp ${ONYZOS_RDP_ENGINE_DIR}/src/keymap.h
    ${ONYZOS_RDP_ENGINE_DIR}/src/input.cpp ${ONYZOS_RDP_ENGINE_DIR}/src/input.h
    ${ONYZOS_RDP_ENGINE_DIR}/src/desktop.cpp ${ONYZOS_RDP_ENGINE_DIR}/src/desktop.h
    ${ONYZOS_RDP_ENGINE_DIR}/src/monitors.cpp ${ONYZOS_RDP_ENGINE_DIR}/src/monitors.h
)
set_target_properties(onyzos-rdp-engine PROPERTIES AUTOMOC ON POSITION_INDEPENDENT_CODE ON)
target_include_directories(onyzos-rdp-engine PUBLIC ${ONYZOS_RDP_ENGINE_DIR}/src)
# Nothing here may lean on API FreeRDP has already marked for removal.
target_compile_definitions(onyzos-rdp-engine PUBLIC WITHOUT_FREERDP_3x_DEPRECATED)
target_link_libraries(onyzos-rdp-engine PUBLIC Qt6::Gui Qt6::Network PkgConfig::FREERDP)
