# Host tests for the port's platform-independent logic.
#
# These run on the build machine, not on a phone: the settings model and the
# frame limiter are pure logic, and a mistake in either shows up as a game
# that starts with the wrong options or a frame rate that drifts. Checking
# them here costs a second and needs neither the NDK nor a device.
#
# The rest of the port is Android-only and is built by native/CMakeLists.txt.
# The two modules tested here deliberately do not include the SDK, which is
# what lets them be built for the host.

cmake_minimum_required(VERSION 3.20)
project(minininjas_host_tests LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

add_executable(test_settings
    test_settings.cpp
    ../src/minininjas_settings.cpp)
target_include_directories(test_settings PRIVATE ../src)

add_executable(test_frame_limiter
    test_frame_limiter.cpp
    ../src/minininjas_frame_limiter.cpp)
target_include_directories(test_frame_limiter PRIVATE ../src)

# The frame budget is a header of pure arithmetic, so the test is the header.
add_executable(test_frame_budget test_frame_budget.cpp)
target_include_directories(test_frame_budget PRIVATE ../src)

# The render mode patch is a header of pure byte handling as well.
add_executable(test_full_frame test_full_frame.cpp)
target_include_directories(test_full_frame PRIVATE ../src)

# The GPU classification is a header of pure string handling: the EGL query
# that produces the strings is Android-only, the rule that reads them is not.
add_executable(test_gpu_classify test_gpu_classify.cpp)
target_include_directories(test_gpu_classify PRIVATE ../src)

# The vendor presets: present mode, vertical blank wait, texture cache.
add_executable(test_profiles test_profiles.cpp)
target_include_directories(test_profiles PRIVATE ../src)

enable_testing()
add_test(NAME settings COMMAND test_settings)
add_test(NAME frame_limiter COMMAND test_frame_limiter)
add_test(NAME frame_budget COMMAND test_frame_budget)
add_test(NAME full_frame COMMAND test_full_frame)
add_test(NAME gpu_classify COMMAND test_gpu_classify)
add_test(NAME profiles COMMAND test_profiles)
