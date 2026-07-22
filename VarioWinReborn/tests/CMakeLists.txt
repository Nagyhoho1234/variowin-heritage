# VarioWinReborn/tests/CMakeLists.txt
add_executable(smoke_test smoke_test.cpp)
target_link_libraries(smoke_test PRIVATE vw_types Qt6::Test)
add_test(NAME SmokeTest COMMAND smoke_test)

# On Windows, Qt's shared DLLs (Qt6Core.dll, Qt6Test.dll, ...) must be on PATH
# for the test executable to load at run time. Without this, ctest fails with
# STATUS_DLL_NOT_FOUND (0xc0000135) even though the binary links and builds fine.
if(WIN32)
    get_target_property(_qt_core_location Qt6::Core LOCATION)
    get_filename_component(_qt_bin_dir "${_qt_core_location}" DIRECTORY)
    set_tests_properties(SmokeTest PROPERTIES ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH}")
endif()

add_executable(test_geoeas_reader test_geoeas_reader.cpp)
target_link_libraries(test_geoeas_reader PRIVATE vw_io_legacy Qt6::Test)
add_test(NAME GeoEasReaderTest COMMAND test_geoeas_reader
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

if(WIN32)
    set_tests_properties(GeoEasReaderTest PROPERTIES ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH}")
endif()
