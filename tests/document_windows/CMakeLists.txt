get_filename_component(_TEST_NAME ${CMAKE_CURRENT_LIST_DIR} NAME)

# DocumentWindowRegistry.hpp is header only and pulls in neither wxWidgets nor
# libslic3r, so this suite builds and runs on its own.
add_executable(${_TEST_NAME}_tests
    ${_TEST_NAME}_tests.cpp
    test_document_window_registry.cpp
    test_document_tab_table.cpp
    )

target_include_directories(${_TEST_NAME}_tests PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(${_TEST_NAME}_tests test_common)
set_property(TARGET ${_TEST_NAME}_tests PROPERTY FOLDER "tests")

# The top level build sets CMAKE_MACOSX_BUNDLE, which would turn the test binary
# into an .app that add_test() cannot find.
set_target_properties(${_TEST_NAME}_tests PROPERTIES MACOSX_BUNDLE OFF)

add_test(${_TEST_NAME}_tests ${_TEST_NAME}_tests ${CATCH_EXTRA_ARGS})
