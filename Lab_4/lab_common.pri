# 实验四各子项目共用编译配置
CONFIG += c++11
CONFIG += release
CONFIG -= debug debug_and_release

# Windows + MinGW：源码含中文字面量，统一按 UTF-8 编译与执行
win32-g++ {
    QMAKE_CXXFLAGS += -finput-charset=UTF-8 -fexec-charset=UTF-8
}
