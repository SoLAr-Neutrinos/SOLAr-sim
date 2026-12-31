# Tests run on the installed package: call `cmake --install` before `ctest`
if (SLAR_USE_NUDEX)
  add_test(NAME nudex_cascade
    COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/nudex/run_nudex_test.sh ${CMAKE_INSTALL_PREFIX} 1000)
  set_tests_properties(nudex_cascade PROPERTIES
    LABELS "physics;nudex"
    TIMEOUT 1800)
endif()
