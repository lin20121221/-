# 串口调试助手 V2024

基于 **Qt 5.12+** 开发的串口调试工具，深色主题 UI。

## 功能特性

| 功能 | 说明 |
|------|------|
| 串口配置 | 串口号、波特率、数据位、校验位、停止位 |
| Hex 收发 | 发送/接收均可切换 Hex 模式 |
| 文字编码 | UTF-8 / GBK / GB2312 / ASCII / UTF-16 / Latin-1，非 Hex 模式下随时切换 |
| 时间戳 | 每条接收记录前加系统时间 `[yyyy-MM-dd hh:mm:ss.zzz]` |
| 自动换行 | 三种模式：空闲超时（可调 ms）、`\r\n`、`\n` |
| 发送换行符 | 非 Hex 发送模式下可选自动追加 `\r\n` 或 `\n` |
| 自动发送 | 定时发送，间隔单位 mS，下拉可选或手动输入 |
| 收发统计 | 只读编辑框显示字节数，**双击清零** |
| 自动清空 | 接收缓冲超过 50,000 字符时自动清空 |
| 保存数据 | 将接收内容保存为 UTF-8 文本文件 |

## 编译方法

### 方式一：qmake（推荐）

```bash
cd serial_debug
qmake serial_debug.pro
make          # Linux/macOS
# 或
mingw32-make  # Windows MinGW
```

### 方式二：CMake

```bash
cd serial_debug
mkdir build && cd build
cmake .. -DCMAKE_PREFIX_PATH=<Qt安装路径>/lib/cmake
cmake --build .
```

### 依赖

- Qt 5.12 或更高版本
- Qt SerialPort 模块（`libQt5SerialPort`）
- C++11 编译器

### Windows 注意事项

- 需要安装 FTDI / CH340 等驱动后虚拟 COM 口才会出现在列表中
- 建议以管理员权限运行（某些 COM 口需要）

## 项目结构

```
serial_debug/
├── main.cpp           # 程序入口
├── mainwindow.h       # 主窗口头文件
├── mainwindow.cpp     # 主窗口实现
├── serial_debug.pro   # qmake 工程文件
├── CMakeLists.txt     # CMake 工程文件
└── README.md          # 本文件
```
