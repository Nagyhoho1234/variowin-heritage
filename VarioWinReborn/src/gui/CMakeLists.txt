add_library(vw_gui_widgets STATIC
    MainWindow.cpp
    Project.cpp
    DataTabWidget.cpp
    LineChartWidget.cpp
    VariogramTabWidget.cpp
    ModelTabWidget.cpp
    PixelMapWidget.cpp
    GridTabWidget.cpp
)
target_include_directories(vw_gui_widgets PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)
target_link_libraries(vw_gui_widgets PUBLIC
    Qt6::Widgets
    vw_types
    vw_io_legacy
    vw_geometry
    vw_variogram
    vw_io_gslib
    vw_model
    vw_io_gdal
    vw_transform
)

add_executable(VarioWinReborn WIN32
    main.cpp
)
target_link_libraries(VarioWinReborn PRIVATE vw_gui_widgets Qt6::Widgets)
