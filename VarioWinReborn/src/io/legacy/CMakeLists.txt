add_library(vw_io_legacy STATIC
    src/geoeas_reader.cpp
    src/surfer_grd.cpp
)
target_include_directories(vw_io_legacy PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_link_libraries(vw_io_legacy PUBLIC Qt6::Core vw_types)
