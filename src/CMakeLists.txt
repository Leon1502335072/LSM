cmake_minimum_required(VERSION 3.15)
project(sub)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_TOOLCHAIN_FILE "/opt/vcpkg/scripts/buildsystems/vcpkg.cmake" CACHE STRING "Vcpkg toolchain file")


include_directories( 
    ../
    ../include
)

find_package(fmt CONFIG REQUIRED)


set(BLOCK_SRC block/block.cc block/block_iterator.cc block/block_cache.cc block/block_meta.cc)
set(ENGINE_SRC engine/engine.cc engine/two_merge_iterator.cc engine/transaction.cc)
set(ITERATOR_SRC iterator/iterator.cc)
set(MEMTABLE_SRC memtable/memtable.cc)
set(REDISWRAPPER_SRC redis_wrapper/redis_wrapper.cc)
set(SKIPLIST_SRC skiplist/skiplist.cc)
set(SST_SRC sst/sst_iterator.cc sst/sst.cc sst/concat_iterator.cc)
set(UTILS_SRC utils/bloom_filter.cc utils/files.cc utils/mmap_file.cc utils/std_file.cc)
set(WAL_SRC wal/record.cc wal/wal.cc)


set( TOTAL_SRC_LIST 
    ${BLOCK_SRC}
    ${ENGINE_SRC}
    ${ITERATOR_SRC}
    ${MEMTABLE_SRC}
    ${SKIPLIST_SRC}
    ${SST_SRC}
    ${UTILS_SRC}
    ${REDISWRAPPER_SRC}
    ${WAL_SRC}
)

add_library(engine STATIC ${TOTAL_SRC_LIST})

target_link_libraries(engine PUBLIC
    fmt::fmt
    stdc++fs
)