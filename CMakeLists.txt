cmake_minimum_required(VERSION 3.18)
project(astra_pro LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

find_package(Threads REQUIRED)
find_package(pybind11 CONFIG REQUIRED)

# Select vendored Orbbec OpenNI2 binaries by architecture
if(CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|arm64|ARM64")
    set(OPENNI2_ARCH "aarch64")
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64|amd64")
    set(OPENNI2_ARCH "x86_64")
else()
    message(FATAL_ERROR "Unsupported architecture for bundled Orbbec OpenNI2: ${CMAKE_SYSTEM_PROCESSOR}")
endif()

set(OPENNI2_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/openni2/include")
set(OPENNI2_LIB_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/openni2/lib/${OPENNI2_ARCH}")
set(OPENNI2_LIBRARY "${OPENNI2_LIB_DIR}/libOpenNI2.so")

if(NOT EXISTS "${OPENNI2_LIBRARY}")
    message(FATAL_ERROR "Orbbec libOpenNI2.so not found at ${OPENNI2_LIBRARY}")
endif()

pybind11_add_module(_core MODULE
    cpp/v4l2_rgb.cpp
    cpp/openni_depth.cpp
    cpp/astra_streamer.cpp
    cpp/bindings.cpp
)

target_include_directories(_core PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/cpp"
    "${OPENNI2_INCLUDE_DIR}"
)

target_link_libraries(_core PRIVATE
    "${OPENNI2_LIBRARY}"
    Threads::Threads
)

# Ensure _core.so finds bundled libOpenNI2.so in the same directory
set_target_properties(_core PROPERTIES
    BUILD_WITH_INSTALL_RPATH TRUE
    INSTALL_RPATH "$ORIGIN"
)

# Install _core and bundled OpenNI2 runtime into the package directory
install(TARGETS _core DESTINATION .)
install(FILES
    "${OPENNI2_LIB_DIR}/libOpenNI2.so"
    "${OPENNI2_LIB_DIR}/OpenNI.ini"
    DESTINATION .
)
install(DIRECTORY "${OPENNI2_LIB_DIR}/OpenNI2" DESTINATION .)
