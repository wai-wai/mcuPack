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

if (MSVC)
  foreach (tgt test_domain test_generator)
    target_compile_options(${tgt} PRIVATE /utf-8 /W3 /permissive-)
  endforeach ()
endif ()
