# VarioWinReborn/src/core/vw_types/CMakeLists.txt
add_library(vw_types STATIC
    # sources added by Tasks 2-5
    src/experimental_variogram.cpp
)
target_include_directories(vw_types PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_link_libraries(vw_types PUBLIC Qt6::Core)
set_target_properties(vw_types PROPERTIES LINKER_LANGUAGE CXX)
