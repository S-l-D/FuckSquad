include(GoogleTest)

# Регистрация тестового бинарника с меткой для CTest (unit / regression)
function(tetric_add_test TARGET_NAME SOURCE_FILE LABEL_NAME)
    add_executable(${TARGET_NAME} ${SOURCE_FILE})
    target_link_libraries(${TARGET_NAME} PRIVATE ${ARGN} GTest::gtest_main)
    target_compile_definitions(${TARGET_NAME} PRIVATE
        TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
    )
    gtest_discover_tests(${TARGET_NAME}
        PROPERTIES LABELS "${LABEL_NAME}"
    )
endfunction()

# Модульные тесты (unit)
tetric_add_test(test_database   test_database.cpp   unit DataBase InOut)
tetric_add_test(test_parser     test_parser.cpp     unit DataBase InOut)
tetric_add_test(test_algorithm  test_algorithm.cpp  unit DataBase InOut Algorithm)
tetric_add_test(test_verificator test_verificator.cpp unit DataBase InOut)

# Golden-регрессионные тесты (regression)
tetric_add_test(test_regression test_regression.cpp regression
    DataBase InOut Algorithm nlohmann_json::nlohmann_json
)