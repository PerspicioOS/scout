find_package(Qt6 REQUIRED COMPONENTS Test)
find_program(DBUS_RUN_SESSION dbus-run-session REQUIRED)

function(scout_test name)
    add_executable(tst_${name} tst_${name}.cpp)
    target_compile_options(tst_${name} PRIVATE -Wall -Wextra)
    target_link_libraries(tst_${name} PRIVATE Qt6::Test ${ARGN})
    add_test(NAME ${name} COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/isolated.sh ${DBUS_RUN_SESSION} $<TARGET_FILE:tst_${name}>)
    set_tests_properties(${name} PROPERTIES TIMEOUT 60)
endfunction()

scout_test(text scoutsearch)
scout_test(engine scoutsearch)
scout_test(model scoutui)
scout_test(files scoutsearch)
scout_test(applications scoutsearch)
scout_test(window scoutui scoutuiplugin)

add_test(NAME cli-version COMMAND scout --version)
set_tests_properties(cli-version PROPERTIES PASS_REGULAR_EXPRESSION "scout ${PROJECT_VERSION}")
add_test(NAME cli-help COMMAND scout --help)
set_tests_properties(cli-help PROPERTIES PASS_REGULAR_EXPRESSION "--background")
add_test(NAME cli-invalid COMMAND scout --nada)
set_tests_properties(cli-invalid PROPERTIES WILL_FAIL TRUE)
# Regras do projeto, versões e arquivos de integração
add_test(NAME static COMMAND sh ${CMAKE_CURRENT_SOURCE_DIR}/static.sh ${PROJECT_SOURCE_DIR} ${PROJECT_VERSION})

# Ferramenta do teste de integração (integration/run.py), que usa um KWin de verdade
find_package(KWayland 6.3 QUIET)
if(KWayland_FOUND)
    add_executable(scouttool EXCLUDE_FROM_ALL integration/scouttool.cpp)
    target_link_libraries(scouttool PRIVATE Qt6::Gui Qt6::DBus Plasma::KWaylandClient)
endif()
