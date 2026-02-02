cmake_minimum_required(VERSION 3.15)
project(test)

include_directories(
    ../include
    ../
)

find_package(GTest CONFIG REQUIRED)

add_executable(test_skiplist test_skiplist.cc)
add_executable(test_skiplist2 test_skiplist2.cc)
add_executable(test_block test_block.cc) 
add_executable(test_blockcache test_blockcache.cc) 
add_executable(test_utils test_utils.cc)
add_executable(test_bloomfilter test_bloomfilter.cc) 
add_executable(test_blockmeta test_blockmeta.cc) 
add_executable(test_memtable test_memtable.cc) 
add_executable(test_sst test_sst.cc)
add_executable(test_lsmengine test_lsmengine.cc)
add_executable(test_record test_record.cc)
add_executable(test_wal test_wal.cc)
add_executable(test_lsm test_lsm.cc)


target_link_libraries(test_skiplist PRIVATE engine GTest::gtest)
target_link_libraries(test_skiplist2 PRIVATE engine GTest::gtest)
target_link_libraries(test_block PRIVATE engine GTest::gtest)
target_link_libraries(test_blockcache PRIVATE engine GTest::gtest)
target_link_libraries(test_utils PRIVATE engine GTest::gtest)
target_link_libraries(test_bloomfilter PRIVATE engine GTest::gtest)
target_link_libraries(test_blockmeta PRIVATE engine GTest::gtest)
target_link_libraries(test_memtable PRIVATE engine GTest::gtest)
target_link_libraries(test_sst PRIVATE engine GTest::gtest)
target_link_libraries(test_lsmengine PRIVATE engine GTest::gtest)
target_link_libraries(test_record PRIVATE engine GTest::gtest)
target_link_libraries(test_wal PRIVATE engine GTest::gtest GTest::gmock)
target_link_libraries(test_lsm PRIVATE engine GTest::gtest)