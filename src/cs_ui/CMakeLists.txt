add_library(cs_ui STATIC cs_ui.cpp)
target_include_directories(cs_ui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(cs_ui PUBLIC cxx_std_17)
