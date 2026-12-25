cmake_minimum_required(VERSION 3.21)
project(NexusEngine VERSION 0.5.0 LANGUAGES CXX)
option(NEXUS_PORTABLE_ONLY "Only the portable Acer protocol and model targets" OFF)

function(nexus_defaults target)
  target_compile_features(${target} PUBLIC cxx_std_17)
  target_include_directories(${target} PUBLIC "${PROJECT_SOURCE_DIR}/include")
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8)
  endif()
  if(WIN32)
    target_compile_definitions(${target} PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _WIN32_WINNT=0x0A00)
  endif()
endfunction()

set(A providers/acer)
add_library(nexus_acer_protocol STATIC
  ${A}/protocol.cpp ${A}/lighting_protocol.cpp ${A}/config_protocol.cpp ${A}/power_protocol.cpp
  ${A}/osd_protocol.cpp ${A}/input_protocol.cpp ${A}/events.cpp ${A}/controller.cpp)
nexus_defaults(nexus_acer_protocol)
add_library(NexusEngine::AcerProtocol ALIAS nexus_acer_protocol)

# Header-only control models (GPU, night light, energy saver, audio display).
add_library(nexus_models INTERFACE)
target_include_directories(nexus_models INTERFACE "${PROJECT_SOURCE_DIR}/modules" "${PROJECT_SOURCE_DIR}/include")
add_library(NexusEngine::Models ALIAS nexus_models)

# Catálogo, capacidades y eventos normalizados (portable).
add_library(nexus_catalog STATIC src/devices/catalog.cpp src/devices/decoder_registry.cpp)
nexus_defaults(nexus_catalog)
add_library(NexusEngine::Catalog ALIAS nexus_catalog)

option(NEXUS_BUILD_TESTS "Build engine tests" OFF)
if(NEXUS_BUILD_TESTS)
  enable_testing()
  add_executable(device_tests tests/device_tests.cpp)
  target_link_libraries(device_tests PRIVATE nexus_catalog)
  add_test(NAME devices COMMAND device_tests)
endif()

if(NEXUS_PORTABLE_ONLY)
  return()
endif()
if(NOT WIN32 OR NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "NexusEngine requires MSVC Windows x64")
endif()

add_library(nexus_core STATIC
  src/core/wmi/core.cpp src/core/wmi/wmi_session.cpp src/core/wmi/wmi_events.cpp
  src/core/session.cpp src/core/platform.cpp src/core/activation.cpp)
nexus_defaults(nexus_core)
target_link_libraries(nexus_core PUBLIC wbemuuid ole32 oleaut32 user32 wtsapi32)
add_library(NexusEngine::Core ALIAS nexus_core)

add_library(nexus_detector STATIC src/devices/detector.cpp)
nexus_defaults(nexus_detector)
target_link_libraries(nexus_detector PUBLIC nexus_catalog advapi32)
add_library(NexusEngine::Detector ALIAS nexus_detector)

add_library(nexus_services STATIC src/services/audio.cpp src/services/brightness.cpp src/services/power_plan.cpp)
nexus_defaults(nexus_services)
target_link_libraries(nexus_services PUBLIC nexus_core ole32 user32 powrprof setupapi advapi32 gdi32)
add_library(NexusEngine::Services ALIAS nexus_services)

set(M modules/controls)
add_library(nexus_controls STATIC ${M}/Audio.cpp ${M}/Radio.cpp ${M}/Performance.cpp ${M}/ControlSession.cpp
  ${M}/SystemActions.cpp ${M}/gpu_telemetry.cpp)
nexus_defaults(nexus_controls)
target_compile_features(nexus_controls PRIVATE cxx_std_20)
target_link_libraries(nexus_controls PUBLIC nexus_models nexus_services
  ole32 oleaut32 propsys runtimeobject windowsapp user32 pdh dxgi gdi32 advapi32
  setupapi cfgmgr32 bthprops iphlpapi ws2_32 bcrypt uuid)
add_library(NexusEngine::Modules ALIAS nexus_controls)

add_library(nexus_acer STATIC
  ${A}/transaction.cpp ${A}/acer.cpp ${A}/hid.cpp ${A}/profiles.cpp ${A}/buttons.cpp ${A}/fans.cpp ${A}/sensors.cpp
  ${A}/graphics.cpp ${A}/mux.cpp ${A}/battery.cpp ${A}/usb.cpp ${A}/display.cpp ${A}/keyboard.cpp
  ${A}/lighting.cpp ${A}/touchpad.cpp ${A}/runtime.cpp)
nexus_defaults(nexus_acer)
target_link_libraries(nexus_acer PUBLIC nexus_acer_protocol nexus_core nexus_services
  hid setupapi advapi32 user32)
add_library(NexusEngine::Acer ALIAS nexus_acer)

add_library(nexus_hp STATIC providers/hp/als.cpp)
nexus_defaults(nexus_hp)
target_link_libraries(nexus_hp PUBLIC nexus_core)
add_library(NexusEngine::HP ALIAS nexus_hp)

if(NEXUS_BUILD_TESTS)
  add_executable(hp_power_tests tests/hp_power_tests.cpp)
  target_link_libraries(hp_power_tests PRIVATE nexus_models)
  target_compile_features(hp_power_tests PRIVATE cxx_std_17)
  add_test(NAME hp_power COMMAND hp_power_tests)
endif()
