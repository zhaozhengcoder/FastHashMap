# 查找所有源文件
file(GLOB_RECURSE SOURCES "*.cpp" "*.cc" "*.cxx")
file(GLOB_RECURSE HEADERS "*.h" "*.hpp" "*.hxx")

# 创建可执行文件或库
add_executable(fastHashMap ${SOURCES})

# 链接库（如果需要）
# target_link_libraries(fastHashMap some_library)

# 设置输出目录
set_target_properties(fastHashMap PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
    LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib
    ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib
)