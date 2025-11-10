cmake_minimum_required(VERSION 3.15)
project(redis_server)


set(CMAKE_VERBOSE_MAKEFILE ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 直接指定路径和库
set(MUDUO_LIBS 
    /usr/local/lib/libmuduo_net.a 
    /usr/local/lib/libmuduo_base.a
)

set(SRC_LIST src/server.cc src/handler.cc)

add_executable(redis_ser ${SRC_LIST})

target_link_libraries(redis_ser engine ${MUDUO_LIBS} pthread)
#target_compile_definitions(redis_ser PRIVATE LSM_DEBUG)