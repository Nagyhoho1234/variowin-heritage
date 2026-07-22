# VarioWinReborn/src/core/vw_geometry/CMakeLists.txt
add_library(vw_geometry STATIC
    src/cell_declustering.cpp
    src/polygon_declustering.cpp
)
target_include_directories(vw_geometry PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_link_libraries(vw_geometry PUBLIC vw_types GEOS::geos_c)
