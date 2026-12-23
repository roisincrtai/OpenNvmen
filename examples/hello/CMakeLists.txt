add_executable(numen_hello main.swift)
set_target_properties(numen_hello PROPERTIES OUTPUT_NAME hello)
target_link_libraries(numen_hello PRIVATE NumenHost)
