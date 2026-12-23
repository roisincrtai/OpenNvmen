add_executable(numen_lake main.swift)
set_target_properties(numen_lake PROPERTIES OUTPUT_NAME lake)
target_link_libraries(numen_lake PRIVATE NumenHost)
