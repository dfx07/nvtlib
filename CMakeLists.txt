cmake_minimum_required(VERSION 3.14)
project(vntlib VERSION 1.0.0 LANGUAGES CXX)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
    message(FATAL_ERROR "In-source builds are not allowed.")
endif()

include(GNUInstallDirs)

option(BUILD_SHARED_LIBS "Build shared library instead of static" OFF)
option(VNTLIB_BUILD_TESTS "Build tests" OFF)
option(VNTLIB_BUILD_EXAMPLES "Build examples" OFF)


add_subdirectory(third_party)
add_subdirectory(src)


if(VNTLIB_BUILD_TESTS AND CMAKE_PROJECT_NAME STREQUAL PROJECT_NAME)
    enable_testing()
    add_subdirectory(tests)
endif()

if(VNTLIB_BUILD_EXAMPLES AND CMAKE_PROJECT_NAME STREQUAL PROJECT_NAME)
    add_subdirectory(examples)
endif()

# Install & Export
install(TARGETS vntlib glm glm-header-only
    EXPORT vntlibTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

install(DIRECTORY include/vntlib
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)

install(EXPORT vntlibTargets
    FILE vntlibTargets.cmake
    NAMESPACE vnt::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/vntlib
)

include(CMakePackageConfigHelpers)
configure_package_config_file(
    cmake/vntlibConfig.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/vntlibConfig.cmake
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/vntlib
)
write_basic_package_version_file(
    ${CMAKE_CURRENT_BINARY_DIR}/vntlibConfigVersion.cmake
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion
)
install(FILES
    ${CMAKE_CURRENT_BINARY_DIR}/vntlibConfig.cmake
    ${CMAKE_CURRENT_BINARY_DIR}/vntlibConfigVersion.cmake
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/vntlib
)
