add_executable(numen_ocean main.swift)
set_target_properties(numen_ocean PROPERTIES OUTPUT_NAME ocean)
target_link_libraries(numen_ocean PRIVATE NumenHost)
