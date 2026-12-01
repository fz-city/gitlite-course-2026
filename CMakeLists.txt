cmake_minimum_required(VERSION 3.10)
project(gitlite LANGUAGES CXX)

# TODO: 请在此处自行完成项目的编译配置。
#
# 要求：
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(gitlite
    main.cpp
    src/Utils.cpp
    src/GitliteException.cpp
    src/Repository.cpp
    src/Commit.cpp
    src/SomeObj.cpp
)

target_include_directories(gitlite PRIVATE
    ${CMAKE_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/include
)


# ==================== ACMOJ 配置（请勿删除）====================
# ACMOJ 的 Git 评测会从仓库根目录读取名为 code 的编译产物。
# 上方必须已经通过 add_executable(gitlite ...) 创建 gitlite 目标。
add_custom_command(
    TARGET gitlite POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "$<TARGET_FILE:gitlite>"
            "${CMAKE_SOURCE_DIR}/code"
    COMMENT "Copying gitlite executable to ACMOJ artifact: code"
    VERBATIM
)
# ================== ACMOJ 配置结束（请勿删除）==================
