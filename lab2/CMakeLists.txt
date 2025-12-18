cmake_minimum_required(VERSION 3.10)
project(ReliableUDP)

set(CMAKE_CXX_STANDARD 11)
add_definitions(-DNOMINMAX)

if(MSVC)
    # add_compile_options(/utf-8)
endif()

add_executable(sender Sender.cpp Utils.cpp)
add_executable(receiver Receiver.cpp Utils.cpp)

if(WIN32)
    target_link_libraries(sender ws2_32)
    target_link_libraries(receiver ws2_32)
endif()
