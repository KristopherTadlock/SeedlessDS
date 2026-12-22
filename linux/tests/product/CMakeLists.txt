# for run_product.py and measure.py
add_library(seedless_devices MODULE devices.c)
target_compile_definitions(seedless_devices PRIVATE _GNU_SOURCE)
target_link_libraries(seedless_devices PRIVATE PkgConfig::SDL2)
set_target_properties(seedless_devices PROPERTIES PREFIX "" OUTPUT_NAME devices)
