cmake_minimum_required(VERSION 3.16)

execute_process(
  COMMAND git describe --tags
  WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
  OUTPUT_VARIABLE ABLS_AGENT_DLS_VERSION
  OUTPUT_STRIP_TRAILING_WHITESPACE
  ERROR_QUIET
)

if(NOT ABLS_AGENT_DLS_VERSION)
  set(ABLS_AGENT_DLS_VERSION "unknown")
endif()

if(ABLS_AGENT_DLS_VERSION MATCHES "^v?([0-9]+\\.[0-9]+)")
  set(ABLS_AGENT_DLS_VERSION_NUMBER "${CMAKE_MATCH_1}")
else()
  set(ABLS_AGENT_DLS_VERSION_NUMBER "0.0")
endif()

project(abls-agent-dls
  VERSION ${ABLS_AGENT_DLS_VERSION_NUMBER}
  DESCRIPTION "Abls Habitat DLS runtime"
  HOMEPAGE_URL "https://docs.abls-habitat.fr"
  LANGUAGES C
)

include(GNUInstallDirs)
find_package(PkgConfig REQUIRED)

pkg_check_modules(GLIB REQUIRED glib-2.0)
pkg_check_modules(JSON_GLIB REQUIRED json-glib-1.0)
pkg_check_modules(ABLS_LIBS REQUIRED abls-libs)
pkg_check_modules(ABLS_AGENT_LIBS REQUIRED abls-agent-libs)

add_executable(abls-agent-dls
  src/dls.c
  src/dls_monitor.c
  src/plugins.c
  src/heure.c
  src/map.c
  src/The_dls_AI.c
  src/The_dls_AO.c
  src/The_dls_BI.c
  src/The_dls_CH.c
  src/The_dls_CI.c
  src/The_dls_DI.c
  src/The_dls_TRIGGER.c
  src/The_dls_DO.c
  src/The_dls_HORLOGE.c
  src/The_dls_MESSAGE.c
  src/messages.c
  src/The_dls_MONO.c
  src/The_dls_REGISTRE.c
  src/The_dls_TEMPO.c
  src/The_dls_VISUEL.c
  src/The_dls_WATCHDOG.c
  src/archive.c
  src/The_dls_data.c
  src/distrib_outputs.c
  src/audio.c
)

target_include_directories(abls-agent-dls PRIVATE
  ${CMAKE_SOURCE_DIR}/include
  ${GLIB_INCLUDE_DIRS}
  ${JSON_GLIB_INCLUDE_DIRS}
  ${ABLS_LIBS_INCLUDE_DIRS}
  ${ABLS_AGENT_LIBS_INCLUDE_DIRS}
)

target_compile_options(abls-agent-dls PRIVATE
  -Wall -Wextra -Wno-unused-parameter -Wno-unused-result -pipe -g -ggdb
)

target_compile_definitions(abls-agent-dls PRIVATE
  ABLS_AGENT_DLS_VERSION="${ABLS_AGENT_DLS_VERSION}"
)

# Plugins D.L.S resolve Dls_data_* from the executable at dlopen time
set_target_properties(abls-agent-dls PROPERTIES ENABLE_EXPORTS ON)

target_link_libraries(abls-agent-dls PRIVATE
  ${GLIB_LIBRARIES}
  ${JSON_GLIB_LIBRARIES}
  ${ABLS_LIBS_EXACT}
  ${ABLS_AGENT_LIBS_LIBRARIES}
)

include(CTest)
if(BUILD_TESTING)
  add_executable(test-plugin-abi tests/test-plugin-abi.c)
  target_include_directories(test-plugin-abi PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${GLIB_INCLUDE_DIRS}
    ${JSON_GLIB_INCLUDE_DIRS}
    ${ABLS_LIBS_INCLUDE_DIRS}
    ${ABLS_AGENT_LIBS_INCLUDE_DIRS}
  )
  target_compile_options(test-plugin-abi PRIVATE -ffunction-sections -fdata-sections)
  target_link_options(test-plugin-abi PRIVATE -Wl,--gc-sections)
  target_link_libraries(test-plugin-abi PRIVATE
    ${GLIB_LIBRARIES} ${JSON_GLIB_LIBRARIES} ${ABLS_LIBS_LIBRARIES} ${CMAKE_DL_LIBS})
  add_test(NAME plugin-abi COMMAND test-plugin-abi)

  add_executable(test-plugin-run tests/test-plugin-run.c)
  target_include_directories(test-plugin-run PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${GLIB_INCLUDE_DIRS}
    ${JSON_GLIB_INCLUDE_DIRS}
    ${ABLS_LIBS_INCLUDE_DIRS}
    ${ABLS_AGENT_LIBS_INCLUDE_DIRS})
  target_compile_options(test-plugin-run PRIVATE -ffunction-sections -fdata-sections)
  target_link_options(test-plugin-run PRIVATE -Wl,--gc-sections)
  target_link_libraries(test-plugin-run PRIVATE
    ${GLIB_LIBRARIES} ${JSON_GLIB_LIBRARIES} ${ABLS_LIBS_LIBRARIES})
  add_test(NAME plugin-run COMMAND test-plugin-run)

  add_executable(test-watchdog-apply
    tests/test-watchdog-apply.c
    src/The_dls_WATCHDOG.c
  )
  target_include_directories(test-watchdog-apply PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${GLIB_INCLUDE_DIRS}
    ${JSON_GLIB_INCLUDE_DIRS}
    ${ABLS_LIBS_INCLUDE_DIRS}
    ${ABLS_AGENT_LIBS_INCLUDE_DIRS}
  )
  target_compile_options(test-watchdog-apply PRIVATE -ffunction-sections -fdata-sections)
  target_link_options(test-watchdog-apply PRIVATE -Wl,--gc-sections)
  target_link_libraries(test-watchdog-apply PRIVATE
    ${GLIB_LIBRARIES} ${JSON_GLIB_LIBRARIES} ${ABLS_LIBS_LIBRARIES} ${ABLS_AGENT_LIBS_LIBRARIES})
  add_test(NAME watchdog-apply COMMAND test-watchdog-apply)

  add_executable(test-trigger tests/test-trigger.c src/The_dls_TRIGGER.c)
  target_include_directories(test-trigger PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${GLIB_INCLUDE_DIRS}
    ${JSON_GLIB_INCLUDE_DIRS}
    ${ABLS_LIBS_INCLUDE_DIRS}
    ${ABLS_AGENT_LIBS_INCLUDE_DIRS})
  target_compile_options(test-trigger PRIVATE -ffunction-sections -fdata-sections)
  target_link_options(test-trigger PRIVATE -Wl,--gc-sections)
  target_link_libraries(test-trigger PRIVATE ${GLIB_LIBRARIES} ${JSON_GLIB_LIBRARIES} ${ABLS_LIBS_LIBRARIES})
  add_test(NAME trigger COMMAND test-trigger)

  add_executable(test-registre tests/test-registre.c src/The_dls_REGISTRE.c)
  target_include_directories(test-registre PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${GLIB_INCLUDE_DIRS}
    ${JSON_GLIB_INCLUDE_DIRS}
    ${ABLS_LIBS_INCLUDE_DIRS}
    ${ABLS_AGENT_LIBS_INCLUDE_DIRS})
  target_compile_options(test-registre PRIVATE -ffunction-sections -fdata-sections)
  target_link_options(test-registre PRIVATE -Wl,--gc-sections)
  target_link_libraries(test-registre PRIVATE ${GLIB_LIBRARIES} ${JSON_GLIB_LIBRARIES} ${ABLS_LIBS_LIBRARIES})
  add_test(NAME registre COMMAND test-registre)

  add_executable(test-visuel tests/test-visuel.c src/The_dls_VISUEL.c)
  target_include_directories(test-visuel PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${GLIB_INCLUDE_DIRS}
    ${JSON_GLIB_INCLUDE_DIRS}
    ${ABLS_LIBS_INCLUDE_DIRS}
    ${ABLS_AGENT_LIBS_INCLUDE_DIRS})
  target_compile_options(test-visuel PRIVATE -ffunction-sections -fdata-sections)
  target_link_options(test-visuel PRIVATE -Wl,--gc-sections)
  target_link_libraries(test-visuel PRIVATE ${GLIB_LIBRARIES} ${JSON_GLIB_LIBRARIES} ${ABLS_LIBS_LIBRARIES})
  add_test(NAME visuel COMMAND test-visuel)

  add_executable(test-audio-trigger tests/test-audio-trigger.c src/audio.c src/The_dls_TRIGGER.c)
  target_include_directories(test-audio-trigger PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${GLIB_INCLUDE_DIRS}
    ${JSON_GLIB_INCLUDE_DIRS}
    ${ABLS_LIBS_INCLUDE_DIRS}
    ${ABLS_AGENT_LIBS_INCLUDE_DIRS})
  target_compile_options(test-audio-trigger PRIVATE -ffunction-sections -fdata-sections)
  target_link_options(test-audio-trigger PRIVATE -Wl,--gc-sections)
  target_link_libraries(test-audio-trigger PRIVATE ${GLIB_LIBRARIES} ${JSON_GLIB_LIBRARIES} ${ABLS_LIBS_LIBRARIES})
  add_test(NAME audio-trigger COMMAND test-audio-trigger)
endif()

install(TARGETS abls-agent-dls
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT runtime
)

install(FILES include/dls_plugin.h
  DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/abls-agent-dls
  COMPONENT runtime
)

execute_process(
  COMMAND pkg-config --variable=systemdsystemunitdir systemd
  OUTPUT_VARIABLE ABLS_SYSTEMD_UNIT_INSTALL_DIR
  OUTPUT_STRIP_TRAILING_WHITESPACE
  ERROR_QUIET
)

if(NOT ABLS_SYSTEMD_UNIT_INSTALL_DIR)
  set(ABLS_SYSTEMD_UNIT_INSTALL_DIR "${CMAKE_INSTALL_PREFIX}/lib/systemd/system")
endif()

install(FILES packaging/systemd/abls-agent-dls.service
  DESTINATION ${ABLS_SYSTEMD_UNIT_INSTALL_DIR}
  COMPONENT runtime
)

set(CPACK_PACKAGE_NAME "abls-agent-dls")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_RELEASE "1")
set(CPACK_PACKAGE_VENDOR "Abls-Habitat")
set(CPACK_PACKAGE_CONTACT "sebastien.lefevre@abls-habitat.fr")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "${PROJECT_DESCRIPTION}")
set(CPACK_PACKAGE_LICENSE "GPLv3")

set(CPACK_GENERATOR "RPM;DEB")
set(CPACK_RPM_COMPONENT_INSTALL ON)
set(CPACK_DEB_COMPONENT_INSTALL ON)
set(CPACK_COMPONENTS_ALL runtime)

set(CPACK_RPM_RUNTIME_PACKAGE_NAME "abls-agent-dls")
set(CPACK_RPM_RUNTIME_PACKAGE_GROUP "abls")
set(CPACK_RPM_RUNTIME_PACKAGE_SUMMARY "Abls-Habitat DLS runtime")
set(CPACK_RPM_RUNTIME_PACKAGE_REQUIRES "glib2, json-glib, abls-libs, abls-agent-libs, shadow-utils, gcc, glib2-devel, json-glib-devel")
set(CPACK_RPM_RUNTIME_POST_INSTALL_SCRIPT_FILE "${CMAKE_SOURCE_DIR}/packaging/rpm/runtime.postinst")
set(CPACK_RPM_RUNTIME_PRE_UNINSTALL_SCRIPT_FILE "${CMAKE_SOURCE_DIR}/packaging/rpm/runtime.preun")
set(CPACK_RPM_RUNTIME_POST_UNINSTALL_SCRIPT_FILE "${CMAKE_SOURCE_DIR}/packaging/rpm/runtime.postun")
set(CPACK_RPM_RUNTIME_FILE_NAME "abls-agent-dls-${PROJECT_VERSION}-${CPACK_PACKAGE_RELEASE}.rpm")
set(CPACK_RPM_RUNTIME_DEBUGINFO_PACKAGE ON)
set(CPACK_RPM_RUNTIME_DEBUGINFO_FILE_NAME "RPM-DEFAULT")
set(CPACK_RPM_RUNTIME_BUILD_SOURCE_DIRS_PREFIX "/usr/src/abls/dls")

set(ABLS_DEBIAN_GLIB_RUNTIME_DEPEND "libglib2.0-0t64 | libglib2.0-0")
set(CPACK_DEBIAN_RUNTIME_PACKAGE_NAME "abls-agent-dls")
set(CPACK_DEBIAN_RUNTIME_PACKAGE_DEPENDS "${ABLS_DEBIAN_GLIB_RUNTIME_DEPEND}, libjson-glib-1.0-0, abls-libs, abls-agent-libs, adduser, gcc, libglib2.0-dev, libjson-glib-dev")
set(CPACK_DEBIAN_RUNTIME_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_RUNTIME_PACKAGE_CONTROL_EXTRA
  "${CMAKE_SOURCE_DIR}/packaging/deb/postinst"
  "${CMAKE_SOURCE_DIR}/packaging/deb/prerm"
  "${CMAKE_SOURCE_DIR}/packaging/deb/postrm"
)

include(CPack)
