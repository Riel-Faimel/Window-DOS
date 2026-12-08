# exCOM

renew-DOS 的用户态程序 SDK 与软件生态。程序是 32 位单块 `.com`，链接基址 `0x500`，
通过 `int 0x2f` 使用文件、流、屏幕和内存服务。

## 构建

需要 `x86_64-elf-g++` / `x86_64-elf-ar` / `x86_64-elf-ld` 和 `mingw32-make`。

```bat
cd app\exCOM

mingw32-make            :: 构建应用 -> .build\dist\*.com
mingw32-make test       :: 构建测试 -> .build\dist\test\*.com
mingw32-make clean      :: 删除 .build
```

## 目录

```
app/exCOM/
├── Makefile            构建入口
├── config/lib.mk       编译 flags、libredos.a（可单独 make -f config/lib.mk）
├── config/app.ld       exCOM 头 + 链接布局（0x500，单块 flat binary）
├── include/            SDK：syscall/start/file/pipe/out/line/screen/text/hexdump
├── lib/                libredos.a 源码
├── app/                程序：一个 .cpp 一个程序
└── test/               验证程序
```

## 写一个新程序

放一个 `app/foo.cpp`，`mingw32-make` 就会产出 `.build/dist/foo.com`，不需要改
Makefile。`app/main.cpp` 是特例，固定产出 `command.com`。

```cpp
#include "start.hpp"
#include "out.hpp"

int main(unsigned, char **) {
    redos::cout << "hello from exCOM\n";
    return 0;
}
```

## 约定

- 入口是 `int main(unsigned argc, char **argv)`，`_start` 由 `lib/start.cpp` 提供；
  全局构造 → `main` → 全局析构 → `int $0x20`。
- 没有标准库：没有 `malloc`/`new`/`iostream`/异常/RTTI/STL。内存用
  `redos::alloc`/`free`，输出用 `redos::cout`，文件用 `redos::file`，
  输入流用 `redos::pipe`，图形用 `redos::screen`/`redos::text`。
- 不用浮点和 SSE（内核不保存 SSE 状态）；不放大的栈上缓冲。
- 路径写 `B:\System\FOO.COM`；相对路径和当前目录只存在于 shell。
- 诊断输出沿用 `[tag] 描述`，如 `[read] open failed: '...'`；失败返回非 0。
- 程序是单块 flat binary，没有重定位，尽量小。

## 现有程序

| 产物 | 源码 | 说明 |
| --- | --- | --- |
| `command.com` | `app/main.cpp` | shell：`dir` `cd` `create` `del` `read` `edit` `set` `path` `help` `exit`、盘符切换、按名运行；环境变量持久化在 `B:\SYSTEM\ENV.DAT` |
| `init.com` | `app/init.cpp` | 拉起 `B:\System\COMMAND.COM` 并等待 |
| `read.com` | `app/read.cpp` | 全屏分页阅读文本 / `-x` 十六进制 |
| `edit.com` | `app/edit.cpp` | 带光标的编辑器；`Ctrl-S` 保存（临时文件 `EDIT.TMP` 落盘后替换）、`Ctrl-Q` 退出；`-x` 编辑字节 |
| `game.com` | `app/game.cpp` | 屏幕 + 鼠标 + 键盘的图形循环 |
| `calc.com` | `app/calc.cpp` | 整数表达式计算器（变量、括号、`0x`） |
| `cc.com` | `app/cc.cpp` | 小型 C 编译器：`cc SOURCE.C OUT.COM`，输出可直接运行的 `.com` |

## 问题反馈

应用自身的问题直接改这里；内核/驱动/加载器的问题按
[app/issue](../issue/README.md) 的模板记录，附最小复现程序。
