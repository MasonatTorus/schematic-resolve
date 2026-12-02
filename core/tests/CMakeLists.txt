add_executable(sr_tests test_main.cpp test_unit.cpp test_golden_layout.cpp test_frames.cpp test_motion.cpp)
target_link_libraries(sr_tests PRIVATE sr_imageio Threads::Threads)
target_compile_definitions(sr_tests PRIVATE
  SR_GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/golden"
  SR_TEST_OUT_DIR="${CMAKE_CURRENT_BINARY_DIR}/out")
file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/out)
add_test(NAME sr_tests COMMAND sr_tests)
