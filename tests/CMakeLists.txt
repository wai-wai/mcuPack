cmake_minimum_required(VERSION 3.20)

# §5.4 第 3 条：domain 必须能脱机单测。这里只用 Qt Test + ctest，不引入任何测试框架。
find_package(Qt6 REQUIRED COMPONENTS Test)

add_executable(test_domain
  test_domain.cpp
  test_domain.h
)
target_link_libraries(test_domain PRIVATE mcupack_domain Qt6::Test Qt6::Core)
add_test(NAME domain COMMAND test_domain)

# 生成器端到端用例：需要本机 pack（tools/ 不入库，缺失时用例自动 skip）
add_executable(test_generator
  test_generator.cpp
  test_generator.h
)
target_link_libraries(test_generator PRIVATE mcupack_app Qt6::Test Qt6::Core)
add_test(NAME generator COMMAND test_generator)

# §6.13.6 第 1 步：设置存储（默认值推导 / 脏检查快照 / 越界钳制），完全脱机
add_executable(test_settings test_settings.cpp)
target_link_libraries(test_settings PRIVATE mcupack_app Qt6::Test Qt6::Core)
add_test(NAME settings COMMAND test_settings)

# §6.13.6 第 2 步：Pack 索引（只给根目录也能列出 pack 与器件；无 pack 时自动 skip）
add_executable(test_pack_locator test_pack_locator.cpp)
target_link_libraries(test_pack_locator PRIVATE mcupack_app Qt6::Test Qt6::Core)
add_test(NAME pack_locator COMMAND test_pack_locator)

if (MSVC)
  foreach (tgt test_domain test_generator test_settings test_pack_locator)
    target_compile_options(${tgt} PRIVATE /utf-8 /W3 /permissive-)
  endforeach ()
endif ()
