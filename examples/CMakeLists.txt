add_executable(pin_example_minimal minimal/main.cpp)
target_link_libraries(pin_example_minimal PRIVATE pin)

add_executable(pin_example_game_engine game_engine/main.cpp)
target_link_libraries(pin_example_game_engine PRIVATE pin)

if(PIN_BUILD_TESTS)
    add_test(NAME pin_example_minimal COMMAND pin_example_minimal)
    add_test(NAME pin_example_game_engine COMMAND pin_example_game_engine)
    set_tests_properties(pin_example_minimal pin_example_game_engine PROPERTIES TIMEOUT 10)
endif()
