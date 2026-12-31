find_package(Qt6 REQUIRED COMPONENTS Test)

set(CMAKE_AUTOMOC ON)

foreach(test_name
    tst_rgbconverter
    tst_dechunker
    tst_unpackerchooser
    tst_wavefiles
    tst_archive
    tst_images
    tst_script
    tst_stage
    tst_stagedbs
    tst_models
    tst_gamefiles
)
    add_executable(${test_name} ${test_name}.cpp Fixtures.h)
    target_link_libraries(${test_name} PRIVATE ${PROJECT_NAME}-core Qt6::Test)
    add_test(NAME ${test_name} COMMAND ${test_name})
endforeach()
