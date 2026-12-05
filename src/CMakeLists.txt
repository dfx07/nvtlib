
#******************* 3rd *******************
# --- 3rd: mathlib (internal lib) ---
# add_library(mathlib SHARED IMPORTED)
# set_target_properties(mathlib PROPERTIES
#   IMPORTED_LOCATION             "${MATHLIB_DIR}/bin/mathlib.dll"
#   IMPORTED_IMPLIB               "${MATHLIB_DIR}/lib/mathlib.lib"
#   INTERFACE_INCLUDE_DIRECTORIES "${MATHLIB_DIR}/include"
# )   
# target_link_libraries(vntlib PRIVATE mathlib)
#******************* 3rd *******************

#******************* vntlib *******************

file(GLOB_RECURSE ALL_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")
file(GLOB_RECURSE ALL_HEADERS "${PROJECT_SOURCE_DIR}/include/*.h")

source_group(TREE "${PROJECT_SOURCE_DIR}/include" 
             PREFIX "Header Files" 
             FILES ${ALL_HEADERS})

source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" 
             PREFIX "Source Files" 
             FILES ${ALL_SOURCES})


message(STATUS "Pattern: ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")

if(NOT ALL_SOURCES)
    message(FATAL_ERROR "Can not found anything .cpp in the src/ folder!")
endif()

# add source and header files for vntlib library
add_library(vntlib 
            ${ALL_SOURCES} ${ALL_HEADERS}
)

add_library(vnt::vnt ALIAS vntlib)

# specify include directories for vntlib
target_include_directories(vntlib
    PUBLIC
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)

target_link_libraries(vntlib PRIVATE glm::glm)

if(WIN32)
    target_link_libraries(vntlib PRIVATE ws2_32 secur32)
endif()

target_compile_features(vntlib PUBLIC cxx_std_14)

target_compile_definitions(vntlib
    PRIVATE
        $<$<BOOL:${BUILD_SHARED_LIBS}>:VNTLIB_EXPORTS>
    PUBLIC
        $<$<BOOL:${BUILD_SHARED_LIBS}>:VNTLIB_SHARED>
)

if(MSVC)
    target_compile_options(vntlib PRIVATE /W4)
else()
    target_compile_options(vntlib PRIVATE -Wall -Wextra -Wpedantic)
endif()
