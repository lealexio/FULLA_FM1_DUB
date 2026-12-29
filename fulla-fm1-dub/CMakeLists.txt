cmake_minimum_required(VERSION 3.16)
project(fulla_fm1_dub C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

option(FULLA_ENABLE_WERROR "Treat compiler warnings as errors" OFF)

function(fulla_apply_warnings target)
    if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
        if(FULLA_ENABLE_WERROR)
            target_compile_options(${target} PRIVATE -Werror)
        endif()
    elseif(MSVC)
        target_compile_options(${target} PRIVATE /W4)
        if(FULLA_ENABLE_WERROR)
            target_compile_options(${target} PRIVATE /WX)
        endif()
    endif()
endfunction()

add_library(fulla_core STATIC
    core/machines/njd_siren.c
    core/machines/synare.c
    core/machines/lickshot.c
    core/machines/bt_preamp.c
    core/fx/echo.c
    core/fx/reverb.c
    core/seq/seq.c
    core/storage/storage.c
    core/protocol/fullanet.c
    core/engine/fulla_engine.c
    core/ui/ui_sprites.c
    core/ui/ui_boot_logo.c
    core/ui/ui_compositor.c
)
target_include_directories(fulla_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/core
)
fulla_apply_warnings(fulla_core)
if(UNIX)
    target_link_libraries(fulla_core PUBLIC m)
endif()

add_executable(fulla_sim_wav
    platform/sim/sim_wav.c
)
target_link_libraries(fulla_sim_wav PRIVATE fulla_core)
fulla_apply_warnings(fulla_sim_wav)
if(UNIX)
    target_link_libraries(fulla_sim_wav PRIVATE m)
endif()

add_executable(fulla_sim_demo
    platform/sim/sim_demo.c
)
target_link_libraries(fulla_sim_demo PRIVATE fulla_core)
fulla_apply_warnings(fulla_sim_demo)
if(UNIX)
    target_link_libraries(fulla_sim_demo PRIVATE m)
endif()

include(CTest)
if(BUILD_TESTING)
    add_executable(fulla_test_core
        platform/sim/test_core.c
    )
    target_link_libraries(fulla_test_core PRIVATE fulla_core)
    fulla_apply_warnings(fulla_test_core)
    if(UNIX)
        target_link_libraries(fulla_test_core PRIVATE m)
    endif()
    add_test(NAME fulla_core_tests COMMAND fulla_test_core)
endif()
