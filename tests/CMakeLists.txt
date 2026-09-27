add_executable(vntlib_tests test_milib.cpp)

target_link_libraries(vntlib_tests PRIVATE vntlib::vntlib)

add_test(NAME vntlib_tests COMMAND vntlib_tests)
