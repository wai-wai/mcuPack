cmake_minimum_required(VERSION 3.20)
project(McuPack VERSION 0.1.0 LANGUAGES CXX)

# ------------------------------------------------------------------------------
# 顶层：只做“工作区”的公共设定，具体目标分到 src/ 与 tests/。
#   构建：cmake -S <repo> -B <repo>/build -G Ninja ...
#   实测契约（§3.1）：C++20、Qt >= 6.8.3、MSVC >= 19.30、CMake >= 3.20
# ------------------------------------------------------------------------------
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 外部构建必须自己开（IDE 源码树里是在顶层 CMakeLists 全局打开的）：
# 否则 moc 不跑，链接时报 metaObject/qt_metacast/qt_metacall 未解析
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

enable_testing()

find_package(Qt6 REQUIRED COMPONENTS Core Widgets Network SerialPort)
find_package(QtCreator REQUIRED)

add_subdirectory(src)
add_subdirectory(tests)
