cmake_minimum_required(VERSION 3.16)
project(CovidSim LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Threads REQUIRED)

file(GLOB_RECURSE CORE_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/Source/*.cpp")
list(REMOVE_ITEM CORE_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/Source/CovidSim.cpp")

file(GLOB SHARED_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/../Shared/*.cpp")

add_library(covidsim_core STATIC ${CORE_SOURCES} ${SHARED_SOURCES})
target_include_directories(covidsim_core PUBLIC Source ../Shared)
target_link_libraries(covidsim_core PUBLIC Threads::Threads)

add_executable(CovidSim Source/CovidSim.cpp)
target_link_libraries(CovidSim PRIVATE covidsim_core)

enable_testing()
add_executable(covidsim_tests Tests/tests.cpp Tests/editor_tests.cpp Tests/population_tests.cpp Tests/world_tests.cpp Tests/behaviour_tests.cpp Tests/transport_tests.cpp Tests/health_tests.cpp Tests/recreation_tests.cpp Tests/mixing_tests.cpp Tests/cars_tests.cpp Tests/meetup_tests.cpp Tests/governance_tests.cpp Tests/together_tests.cpp Tests/travel_tests.cpp Tests/routes_tests.cpp Tests/roads_tests.cpp Tests/closures_tests.cpp Tests/parking_tests.cpp Tests/slowdowns_tests.cpp Tests/fingerprint_tests.cpp Tests/beds_tests.cpp Tests/money_tests.cpp Tests/approval_tests.cpp Tests/crime_tests.cpp Tests/police_tests.cpp Tests/prison_tests.cpp Tests/base_town_tests.cpp Tests/benefits_tests.cpp Tests/records_tests.cpp)
target_link_libraries(covidsim_tests PRIVATE covidsim_core)
target_compile_definitions(covidsim_tests PRIVATE COVIDSIM_EXE="$<TARGET_FILE:CovidSim>" CVSN_EXE="$<TARGET_FILE:cvsn>"
  COVIDSIM_SCENARIOS="${CMAKE_CURRENT_SOURCE_DIR}/../Scenarios")
add_dependencies(covidsim_tests CovidSim cvsn)
add_test(NAME covidsim_tests COMMAND covidsim_tests)
set_tests_properties(covidsim_tests PROPERTIES TIMEOUT 1800)

add_executable(covidsim_benchmark Tests/benchmark.cpp)
target_link_libraries(covidsim_benchmark PRIVATE covidsim_core)

add_executable(cvsn Tools/cvsn.cpp)
target_link_libraries(cvsn PRIVATE covidsim_core)

add_executable(governments Tools/governments.cpp)
target_link_libraries(governments PRIVATE covidsim_core)

add_executable(punctuality Tools/punctuality.cpp)
target_link_libraries(punctuality PRIVATE covidsim_core)

add_executable(fingerprint Tools/fingerprint.cpp)
target_link_libraries(fingerprint PRIVATE covidsim_core)

add_executable(crime_rates Tools/crime_rates.cpp)
target_link_libraries(crime_rates PRIVATE covidsim_core)
