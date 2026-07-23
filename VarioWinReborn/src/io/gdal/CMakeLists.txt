# VarioWinReborn/src/io/gdal/CMakeLists.txt
add_library(vw_io_gdal STATIC
    src/vector_reader.cpp
    # further sources added by Task 3
)
target_include_directories(vw_io_gdal PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_link_libraries(vw_io_gdal PUBLIC vw_types GDAL::GDAL)
set_target_properties(vw_io_gdal PROPERTIES LINKER_LANGUAGE CXX)
