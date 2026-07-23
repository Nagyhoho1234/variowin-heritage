# VarioWinReborn/src/core/vw_transform/CMakeLists.txt
add_library(vw_transform STATIC
    src/data_transform.cpp
)
target_include_directories(vw_transform PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)
set_target_properties(vw_transform PROPERTIES LINKER_LANGUAGE CXX)
