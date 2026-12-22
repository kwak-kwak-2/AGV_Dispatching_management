cmake_minimum_required(VERSION 3.16)
project(agv_dispatch_optimization LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(OpenMP)

function(add_agv_target name src_path)
    add_executable(${name} ${src_path})
    target_include_directories(${name} PRIVATE ${CMAKE_SOURCE_DIR}/src)
    if(MSVC)
        target_compile_options(${name} PRIVATE /O2 /W3)
    else()
        target_compile_options(${name} PRIVATE -O2 -Wall -Wextra)
    endif()
    if(OpenMP_CXX_FOUND)
        target_link_libraries(${name} PRIVATE OpenMP::OpenMP_CXX)
    endif()
endfunction()

# Core engines
add_agv_target(agv_solver               src/core/agv_solver.cpp)
add_agv_target(alternating_flow_beam_sa src/core/alternating_flow_beam_sa.cpp)
add_agv_target(ocba_ils_beam_v6         src/core/ocba_ils_beam_v6.cpp)
add_agv_target(dfs_bnb_solo             src/core/dfs_bnb_solo.cpp)
add_agv_target(export_dir_dataset       src/core/export_dir_dataset.cpp)

# Individual experiment scripts
add_agv_target(exp_cost_ratio_dir_11_15 experiments/kmj_scripts/exp_cost_ratio_dir_11_15.cpp)
add_agv_target(exp_band_polish_11_15    experiments/kmj_scripts/exp_band_polish_11_15.cpp)
add_agv_target(exp_bottleneck_cycle_lns experiments/kmj_scripts/exp_bottleneck_cycle_lns.cpp)
add_agv_target(exp_unified_pipeline_1_500 experiments/kmj_scripts/exp_unified_pipeline_1_500.cpp)
add_agv_target(leaderboard_polish_11_15 experiments/kmj_scripts/leaderboard_polish_11_15.cpp)
