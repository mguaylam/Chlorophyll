# Decisions of the TCU. No ESP-IDF header in here: everything is tested on the computer.
idf_component_register(SRC_DIRS "src"
                       INCLUDE_DIRS "include")
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Werror)
