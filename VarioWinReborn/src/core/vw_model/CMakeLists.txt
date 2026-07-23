# VarioWinReborn/src/core/vw_model/CMakeLists.txt
add_library(vw_model STATIC
    src/auto_fit.cpp
    src/ordinary_kriging.cpp
    src/cross_validation.cpp
)
target_include_directories(vw_model PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_link_libraries(vw_model PUBLIC vw_types)
