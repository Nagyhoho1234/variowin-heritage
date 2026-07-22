# VarioWinReborn/src/core/vw_types/CMakeLists.txt
add_library(vw_types STATIC
    src/dataset.cpp
    src/grid2d.cpp
    src/experimental_variogram.cpp
    src/variogram_model.cpp
    src/grid_rasterize.cpp
)
target_include_directories(vw_types PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_link_libraries(vw_types PUBLIC Qt6::Core)
set_target_properties(vw_types PROPERTIES LINKER_LANGUAGE CXX)
