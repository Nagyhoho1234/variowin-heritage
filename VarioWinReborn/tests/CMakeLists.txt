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

add_executable(test_grid_rasterize test_grid_rasterize.cpp)
target_link_libraries(test_grid_rasterize PRIVATE vw_types Qt6::Test)
add_test(NAME GridRasterizeTest COMMAND test_grid_rasterize)

if(WIN32)
    set_tests_properties(GridRasterizeTest PROPERTIES ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH}")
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

add_executable(test_main_window test_main_window.cpp)
target_link_libraries(test_main_window PRIVATE vw_gui_widgets Qt6::Test)
add_test(NAME MainWindowTest COMMAND test_main_window)

if(WIN32)
    # QMainWindow-based tests need a real QGuiApplication platform plugin
    # ("offscreen" here), and Qt only auto-discovers qt.conf/the plugins
    # directory when it sits next to the running executable (via
    # windeployqt). Our test binaries live in build/bin/Debug, not next to
    # Qt6Core.dll, so QT_QPA_PLATFORM=offscreen alone is not enough — Qt
    # fails with "Could not find the Qt platform plugin 'offscreen'".
    # Point it at the plugins directory explicitly.
    get_filename_component(_qt_root_dir "${_qt_bin_dir}" DIRECTORY)
    set(_qt_plugin_dir "${_qt_root_dir}/plugins")
    set_tests_properties(MainWindowTest PROPERTIES
        ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH};QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORM_PLUGIN_PATH=${_qt_plugin_dir}/platforms;QT_PLUGIN_PATH=${_qt_plugin_dir}")
else()
    # Linux/apt-installed Qt6 already knows its own plugin search paths;
    # only QT_QPA_PLATFORM needs to be forced to offscreen for headless CI.
    set_tests_properties(MainWindowTest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

add_executable(test_project test_project.cpp)
target_link_libraries(test_project PRIVATE vw_gui_widgets Qt6::Test)
add_test(NAME ProjectTest COMMAND test_project
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

if(WIN32)
    set_tests_properties(ProjectTest PROPERTIES
        ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH};QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORM_PLUGIN_PATH=${_qt_plugin_dir}/platforms;QT_PLUGIN_PATH=${_qt_plugin_dir}")
else()
    set_tests_properties(ProjectTest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

add_executable(test_data_tab_widget test_data_tab_widget.cpp)
target_link_libraries(test_data_tab_widget PRIVATE vw_gui_widgets Qt6::Test)
add_test(NAME DataTabWidgetTest COMMAND test_data_tab_widget
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

if(WIN32)
    set_tests_properties(DataTabWidgetTest PROPERTIES
        ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH};QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORM_PLUGIN_PATH=${_qt_plugin_dir}/platforms;QT_PLUGIN_PATH=${_qt_plugin_dir}")
else()
    set_tests_properties(DataTabWidgetTest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

add_executable(test_line_chart_widget test_line_chart_widget.cpp)
target_link_libraries(test_line_chart_widget PRIVATE vw_gui_widgets Qt6::Test)
add_test(NAME LineChartWidgetTest COMMAND test_line_chart_widget)

if(WIN32)
    set_tests_properties(LineChartWidgetTest PROPERTIES
        ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH};QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORM_PLUGIN_PATH=${_qt_plugin_dir}/platforms;QT_PLUGIN_PATH=${_qt_plugin_dir}")
else()
    set_tests_properties(LineChartWidgetTest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

add_executable(test_variogram_tab_widget test_variogram_tab_widget.cpp)
target_link_libraries(test_variogram_tab_widget PRIVATE vw_gui_widgets Qt6::Test)
add_test(NAME VariogramTabWidgetTest COMMAND test_variogram_tab_widget
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

if(WIN32)
    set_tests_properties(VariogramTabWidgetTest PROPERTIES
        ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH};QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORM_PLUGIN_PATH=${_qt_plugin_dir}/platforms;QT_PLUGIN_PATH=${_qt_plugin_dir}")
else()
    set_tests_properties(VariogramTabWidgetTest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

add_executable(test_model_tab_widget test_model_tab_widget.cpp)
target_link_libraries(test_model_tab_widget PRIVATE vw_gui_widgets Qt6::Test)
add_test(NAME ModelTabWidgetTest COMMAND test_model_tab_widget
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

if(WIN32)
    set_tests_properties(ModelTabWidgetTest PROPERTIES
        ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH};QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORM_PLUGIN_PATH=${_qt_plugin_dir}/platforms;QT_PLUGIN_PATH=${_qt_plugin_dir}")
else()
    set_tests_properties(ModelTabWidgetTest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

add_executable(test_pixel_map_widget test_pixel_map_widget.cpp)
target_link_libraries(test_pixel_map_widget PRIVATE vw_gui_widgets Qt6::Test)
add_test(NAME PixelMapWidgetTest COMMAND test_pixel_map_widget)

if(WIN32)
    set_tests_properties(PixelMapWidgetTest PROPERTIES
        ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH};QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORM_PLUGIN_PATH=${_qt_plugin_dir}/platforms;QT_PLUGIN_PATH=${_qt_plugin_dir}")
else()
    set_tests_properties(PixelMapWidgetTest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

add_executable(test_grid_tab_widget test_grid_tab_widget.cpp)
target_link_libraries(test_grid_tab_widget PRIVATE vw_gui_widgets Qt6::Test)
add_test(NAME GridTabWidgetTest COMMAND test_grid_tab_widget
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

if(WIN32)
    set_tests_properties(GridTabWidgetTest PROPERTIES
        ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH};QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORM_PLUGIN_PATH=${_qt_plugin_dir}/platforms;QT_PLUGIN_PATH=${_qt_plugin_dir}")
else()
    set_tests_properties(GridTabWidgetTest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

add_executable(test_polygon_declustering test_polygon_declustering.cpp)
target_link_libraries(test_polygon_declustering PRIVATE vw_geometry Qt6::Test)
add_test(NAME PolygonDeclusteringTest COMMAND test_polygon_declustering)

if(WIN32)
    set_tests_properties(PolygonDeclusteringTest PROPERTIES ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH}")
endif()

add_executable(test_variogram_surface test_variogram_surface.cpp)
target_link_libraries(test_variogram_surface PRIVATE vw_variogram Qt6::Test)
add_test(NAME VariogramSurfaceTest COMMAND test_variogram_surface)

if(WIN32)
    set_tests_properties(VariogramSurfaceTest PROPERTIES ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH}")
endif()

add_executable(test_geos_smoke test_geos_smoke.cpp)
target_link_libraries(test_geos_smoke PRIVATE GEOS::geos_c Qt6::Test)
add_test(NAME GeosSmokeTest COMMAND test_geos_smoke)

if(WIN32)
    set_tests_properties(GeosSmokeTest PROPERTIES ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH}")
endif()

add_executable(test_auto_fit test_auto_fit.cpp)
target_link_libraries(test_auto_fit PRIVATE vw_model Qt6::Test)
add_test(NAME AutoFitTest COMMAND test_auto_fit)

if(WIN32)
    set_tests_properties(AutoFitTest PROPERTIES ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH}")
endif()

add_executable(test_ordinary_kriging test_ordinary_kriging.cpp)
target_link_libraries(test_ordinary_kriging PRIVATE vw_model Qt6::Test)
add_test(NAME OrdinaryKrigingTest COMMAND test_ordinary_kriging)

if(WIN32)
    set_tests_properties(OrdinaryKrigingTest PROPERTIES ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH}")
endif()

add_executable(test_cross_validation test_cross_validation.cpp)
target_link_libraries(test_cross_validation PRIVATE vw_model Qt6::Test)
add_test(NAME CrossValidationTest COMMAND test_cross_validation)

if(WIN32)
    set_tests_properties(CrossValidationTest PROPERTIES ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH}")
endif()

add_executable(test_gdal_smoke test_gdal_smoke.cpp)
target_link_libraries(test_gdal_smoke PRIVATE GDAL::GDAL Qt6::Test)
add_test(NAME GdalSmokeTest COMMAND test_gdal_smoke)

if(WIN32)
    set_tests_properties(GdalSmokeTest PROPERTIES ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH}")
endif()

add_executable(test_gdal_vector_reader test_gdal_vector_reader.cpp)
target_link_libraries(test_gdal_vector_reader PRIVATE vw_io_gdal Qt6::Test)
add_test(NAME GdalVectorReaderTest COMMAND test_gdal_vector_reader
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})

if(WIN32)
    set_tests_properties(GdalVectorReaderTest PROPERTIES ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH}")
endif()

add_executable(test_gdal_raster_io test_gdal_raster_io.cpp)
target_link_libraries(test_gdal_raster_io PRIVATE vw_io_gdal Qt6::Test)
add_test(NAME GdalRasterIOTest COMMAND test_gdal_raster_io)

if(WIN32)
    set_tests_properties(GdalRasterIOTest PROPERTIES ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH}")
endif()

add_executable(test_data_transform test_data_transform.cpp)
target_link_libraries(test_data_transform PRIVATE vw_transform Qt6::Test)
add_test(NAME DataTransformTest COMMAND test_data_transform)

if(WIN32)
    set_tests_properties(DataTransformTest PROPERTIES ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH}")
endif()
