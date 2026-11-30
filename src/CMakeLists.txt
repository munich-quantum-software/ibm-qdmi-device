# Copyright (c) 2026 Munich Quantum Software Company GmbH
# All rights reserved.
#
# Licensed under the Apache License v2.0 with LLVM Exceptions (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
# https://llvm.org/LICENSE.txt
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS, WITHOUT
# WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied. See the
# License for the specific language governing permissions and limitations under
# the License.
#
# SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
# Keep the notices of the fetched libraries with their compiled code.
set(notice_dir "${CMAKE_INSTALL_DATADIR}/licenses/${QDMI_TARGET_NAME}")
if(SKBUILD)
  set(notice_dir "${SKBUILD_METADATA_DIR}/licenses")
else()
  install(
    FILES "${PROJECT_SOURCE_DIR}/LICENSE"
    DESTINATION "${notice_dir}"
    COMPONENT ${QDMI_TARGET_NAME}_Runtime)
endif()
# manylinux wheel repair bundles the OpenSSL 3 libraries from this RPM.
set(openssl_notice "/usr/share/licenses/openssl3-libs/LICENSE.txt")
if(SKBUILD
   AND CMAKE_SYSTEM_NAME STREQUAL "Linux"
   AND EXISTS "${openssl_notice}")
  install(
    FILES "${openssl_notice}"
    DESTINATION "${notice_dir}/openssl"
    COMPONENT ${QDMI_TARGET_NAME}_Runtime)
endif()
set(dependencies qdmi cpr curl nlohmann_json zlib)
set(licenses LICENSE LICENSE COPYING LICENSE.MIT LICENSE.md)
foreach(dependency filename IN ZIP_LISTS dependencies licenses)
  FetchContent_GetProperties(${dependency})
  if(${dependency}_SOURCE_DIR)
    install(
      FILES "${${dependency}_SOURCE_DIR}/${filename}"
      DESTINATION "${notice_dir}/${dependency}"
      COMPONENT ${QDMI_TARGET_NAME}_Runtime)
  endif()
endforeach()

generate_prefixed_qdmi_headers(${QDMI_PREFIX})

add_library(
  ibm-qdmi-core OBJECT
  Auth.cpp
  Device.cpp
  Http.cpp
  Job.cpp
  Metadata.cpp
  Program.cpp
  Qpy.cpp)
add_library(ibm::qdmi_device_internals ALIAS ibm-qdmi-core)
target_compile_features(ibm-qdmi-core PUBLIC cxx_std_20)
target_include_directories(
  ibm-qdmi-core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}" "${PROJECT_SOURCE_DIR}/include"
                       "${CMAKE_CURRENT_BINARY_DIR}/include")
target_compile_definitions(
  ibm-qdmi-core
  PRIVATE IBM_QDMI_device_EXPORTS QDMI_VERSION="${IBM_QDMI_QDMI_VERSION}"
          $<$<PLATFORM_ID:Windows>:NOMINMAX>
  INTERFACE $<$<PLATFORM_ID:Windows>:IBM_QDMI_STATIC_DEFINE>)
target_link_libraries(
  ibm-qdmi-core
  PUBLIC cpr::cpr nlohmann_json::nlohmann_json zlib-ng::zlib
  PRIVATE qdmi::qdmi_project_warnings)
set_target_properties(ibm-qdmi-core PROPERTIES CXX_VISIBILITY_PRESET hidden
                                               VISIBILITY_INLINES_HIDDEN ON)

add_library(${QDMI_TARGET_NAME} SHARED)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  # Repaired runtime libraries live beside the device in native archives.
  set_property(
    TARGET ${QDMI_TARGET_NAME}
    APPEND
    PROPERTY INSTALL_RPATH "$ORIGIN")
endif()
add_library(ibm-qdmi-device::ibm-qdmi-device ALIAS ${QDMI_TARGET_NAME})
target_compile_features(${QDMI_TARGET_NAME} PRIVATE cxx_std_20)
target_compile_definitions(${QDMI_TARGET_NAME} PRIVATE IBM_QDMI_device_EXPORTS)
target_link_libraries(${QDMI_TARGET_NAME} PRIVATE ibm-qdmi-core qdmi::qdmi_project_warnings)
configure_qdmi_exports(
  TARGET
  ${QDMI_TARGET_NAME}
  PREFIX
  "${QDMI_PREFIX}"
  INTERFACE
  device
  EXTRA_SYMBOLS
  IBM_QDMI_device_last_diagnostic)

set_target_properties(
  ${QDMI_TARGET_NAME}
  PROPERTIES VERSION ${PROJECT_VERSION}
             SOVERSION ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}
             C_VISIBILITY_PRESET hidden
             CXX_VISIBILITY_PRESET hidden
             VISIBILITY_INLINES_HIDDEN ON)
target_sources(
  ${QDMI_TARGET_NAME}
  PUBLIC FILE_SET
         public_headers
         TYPE
         HEADERS
         BASE_DIRS
         "${CMAKE_CURRENT_BINARY_DIR}/include"
         "${PROJECT_SOURCE_DIR}/include"
         FILES
         "${CMAKE_CURRENT_BINARY_DIR}/include/ibm_qdmi/device.h"
         "${CMAKE_CURRENT_BINARY_DIR}/include/ibm_qdmi/constants.h"
         "${CMAKE_CURRENT_BINARY_DIR}/include/ibm_qdmi/types.h"
         "${CMAKE_CURRENT_BINARY_DIR}/include/ibm_qdmi/export.h")
target_sources(
  ${QDMI_TARGET_NAME}
  PUBLIC FILE_SET
         public_headers
         TYPE
         HEADERS
         FILES
         "${PROJECT_SOURCE_DIR}/include/ibm-qdmi-device/constants.h"
         "${PROJECT_SOURCE_DIR}/include/ibm-qdmi-device/diagnostics.h")

if(IBM_QDMI_ENABLE_COVERAGE)
  target_link_libraries(ibm-qdmi-core PUBLIC qdmi::qdmi_coverage_flags)
endif()

set(IBM_QDMI_CONFIG_INSTALL_DIR "${CMAKE_INSTALL_DATADIR}/cmake/${QDMI_TARGET_NAME}")
set(IBM_QDMI_CATALOG_NAME "${QDMI_TARGET_NAME}.qdmi.json")
set(IBM_QDMI_LIBRARY_FILE "$<TARGET_FILE_NAME:${QDMI_TARGET_NAME}>")
configure_file("${PROJECT_SOURCE_DIR}/cmake/${QDMI_TARGET_NAME}.qdmi.json.in"
               "${CMAKE_CURRENT_BINARY_DIR}/catalogue.gen.in" @ONLY)
set(IBM_QDMI_CATALOG "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/${IBM_QDMI_CATALOG_NAME}")
file(
  GENERATE
  OUTPUT "${IBM_QDMI_CATALOG}"
  INPUT "${CMAKE_CURRENT_BINARY_DIR}/catalogue.gen.in")
add_custom_command(
  TARGET ${QDMI_TARGET_NAME}
  POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${IBM_QDMI_CATALOG}"
          "$<TARGET_FILE_DIR:${QDMI_TARGET_NAME}>/${IBM_QDMI_CATALOG_NAME}")
set_target_properties(
  ${QDMI_TARGET_NAME}
  PROPERTIES QDMI_DEVICE_ID "ibm.default"
             QDMI_DEVICE_PREFIX "IBM"
             QDMI_MANIFEST_NAME "${IBM_QDMI_CATALOG_NAME}")
set_property(
  TARGET ${QDMI_TARGET_NAME}
  APPEND
  PROPERTY EXPORT_PROPERTIES QDMI_DEVICE_ID QDMI_DEVICE_PREFIX QDMI_MANIFEST_NAME)
if(WIN32)
  set(IBM_QDMI_CATALOG_INSTALL_DIR "${CMAKE_INSTALL_BINDIR}")
else()
  set(IBM_QDMI_CATALOG_INSTALL_DIR "${CMAKE_INSTALL_LIBDIR}")
endif()
install(
  FILES "${IBM_QDMI_CATALOG}"
  DESTINATION "${IBM_QDMI_CATALOG_INSTALL_DIR}"
  COMPONENT ${QDMI_TARGET_NAME}_Runtime)
configure_package_config_file(
  "${PROJECT_SOURCE_DIR}/cmake/${QDMI_TARGET_NAME}-config.cmake.in"
  "${CMAKE_CURRENT_BINARY_DIR}/${QDMI_TARGET_NAME}-config.cmake"
  INSTALL_DESTINATION ${IBM_QDMI_CONFIG_INSTALL_DIR}
  NO_SET_AND_CHECK_MACRO NO_CHECK_REQUIRED_COMPONENTS_MACRO)
write_basic_package_version_file(
  "${CMAKE_CURRENT_BINARY_DIR}/${QDMI_TARGET_NAME}-config-version.cmake"
  VERSION ${PROJECT_VERSION}
  COMPATIBILITY SameMinorVersion)
install(
  FILES "${CMAKE_CURRENT_BINARY_DIR}/${QDMI_TARGET_NAME}-config.cmake"
        "${CMAKE_CURRENT_BINARY_DIR}/${QDMI_TARGET_NAME}-config-version.cmake"
  DESTINATION ${IBM_QDMI_CONFIG_INSTALL_DIR}
  COMPONENT ${QDMI_TARGET_NAME}_Development)
install(
  TARGETS ${QDMI_TARGET_NAME}
  EXPORT ${QDMI_TARGET_NAME}-targets
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT ${QDMI_TARGET_NAME}_Runtime
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
          COMPONENT ${QDMI_TARGET_NAME}_Runtime
          NAMELINK_COMPONENT ${QDMI_TARGET_NAME}_Development
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
          COMPONENT ${QDMI_TARGET_NAME}_Development
          FILE_SET public_headers
          DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
          COMPONENT ${QDMI_TARGET_NAME}_Development)
install(
  EXPORT ${QDMI_TARGET_NAME}-targets
  NAMESPACE ibm-qdmi-device::
  DESTINATION ${IBM_QDMI_CONFIG_INSTALL_DIR}
  COMPONENT ${QDMI_TARGET_NAME}_Development)
