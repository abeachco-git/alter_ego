# Runtime-only seed transport; the standalone generator never includes this module.
if(NOT TARGET ae_seed_transport)
    add_library(ae_seed_transport STATIC
        "${CMAKE_CURRENT_LIST_DIR}/../src/SeedArchive.cpp"
        "${CMAKE_CURRENT_LIST_DIR}/../lib/miniz/miniz.c"
        "${CMAKE_CURRENT_LIST_DIR}/../lib/miniz/miniz_tinfl.c")
    target_include_directories(ae_seed_transport PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../lib/miniz")
    target_compile_definitions(ae_seed_transport PRIVATE
        MINIZ_NO_ARCHIVE_APIS MINIZ_NO_DEFLATE_APIS MINIZ_NO_ZLIB_APIS
        MINIZ_NO_STDIO MINIZ_NO_TIME MINIZ_NO_MALLOC MINIZ_NO_ZLIB_COMPATIBLE_NAMES)
    target_compile_features(ae_seed_transport PRIVATE cxx_std_17)
endif()
