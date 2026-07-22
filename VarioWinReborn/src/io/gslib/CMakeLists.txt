# VarioWinReborn/src/io/gslib/CMakeLists.txt
add_library(vw_io_gslib STATIC
    src/variogram_export.cpp
)
target_include_directories(vw_io_gslib PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_link_libraries(vw_io_gslib PUBLIC vw_types)
