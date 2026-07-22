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

add_executable(test_dataset test_dataset.cpp)
target_link_libraries(test_dataset PRIVATE vw_types Qt6::Test)
add_test(NAME DatasetTest COMMAND test_dataset)

if(WIN32)
    set_tests_properties(DatasetTest PROPERTIES ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH}")
endif()

add_executable(test_grid2d test_grid2d.cpp)
target_link_libraries(test_grid2d PRIVATE vw_types Qt6::Test)
add_test(NAME Grid2DTest COMMAND test_grid2d)

if(WIN32)
    set_tests_properties(Grid2DTest PROPERTIES ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH}")
endif()

add_executable(test_experimental_variogram test_experimental_variogram.cpp)
target_link_libraries(test_experimental_variogram PRIVATE vw_types Qt6::Test)
add_test(NAME ExperimentalVariogramTest COMMAND test_experimental_variogram)

if(WIN32)
    set_tests_properties(ExperimentalVariogramTest PROPERTIES ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH}")
endif()

add_executable(test_variogram_model test_variogram_model.cpp)
target_link_libraries(test_variogram_model PRIVATE vw_types Qt6::Test)
add_test(NAME VariogramModelTest COMMAND test_variogram_model)

if(WIN32)
    set_tests_properties(VariogramModelTest PROPERTIES ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH}")
endif()

add_executable(test_geoeas_reader test_geoeas_reader.cpp)
target_link_libraries(test_geoeas_reader PRIVATE vw_io_legacy Qt6::Test)
add_test(NAME GeoEasReaderTest COMMAND test_geoeas_reader
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

if(WIN32)
    set_tests_properties(GeoEasReaderTest PROPERTIES ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH}")
endif()

add_executable(test_gslib_export test_gslib_export.cpp)
target_link_libraries(test_gslib_export PRIVATE vw_io_gslib Qt6::Test)
add_test(NAME GslibExportTest COMMAND test_gslib_export)

if(WIN32)
    set_tests_properties(GslibExportTest PROPERTIES ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH}")
endif()

add_executable(test_surfer_grd test_surfer_grd.cpp)
target_link_libraries(test_surfer_grd PRIVATE vw_io_legacy Qt6::Test)
add_test(NAME SurferGrdTest COMMAND test_surfer_grd
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

if(WIN32)
    set_tests_properties(SurferGrdTest PROPERTIES ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH}")
endif()

add_executable(test_cell_declustering test_cell_declustering.cpp)
target_link_libraries(test_cell_declustering PRIVATE vw_geometry Qt6::Test)
add_test(NAME CellDeclusteringTest COMMAND test_cell_declustering)

if(WIN32)
    set_tests_properties(CellDeclusteringTest PROPERTIES ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH}")
endif()

add_executable(test_variogram_computation test_variogram_computation.cpp)
target_link_libraries(test_variogram_computation PRIVATE vw_variogram vw_io_legacy Qt6::Test)
add_test(NAME VariogramComputationTest COMMAND test_variogram_computation
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

if(WIN32)
    set_tests_properties(VariogramComputationTest PROPERTIES ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH}")
endif()
