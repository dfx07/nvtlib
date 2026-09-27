# Third party libraries already cmake project
# *** glm
# only add_library if your library is not a cmake project, otherwise use add_subdirectory 

set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
set(GLM_BUILD_TESTS OFF CACHE BOOL "" FORCE)

add_subdirectory(glm)

# If glm is not a cmake project, you can use add_library to create an interface library for glm
#       add_library(glm INTERFACE)
#       add_library(glm::glm ALIAS glm)
#       target_include_directories(glm INTERFACE 
#          $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/glm>
#       )
