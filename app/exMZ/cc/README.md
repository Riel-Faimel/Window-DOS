# cc.exe — exMZ C 编译器

把 C 子集编译成 exMZ 可执行文件。

```bat
mingw32-make
:: 产物 .build\dist\cc.exe

:: 在系统里：
cc SOURCE.C OUTPUT.EXE
```

## 支持

- 类型：`int`、`char`、`struct`（可嵌套）、`void`；指针 `int *` / `char *` / `struct T *` / `void *`，
  多级指针也支持；全局与局部变量，块作用域。
- 声明初始化：`int x = 5;`、`char *s = "hi";`，局部在声明处赋值，全局在 `main` 前按源码顺序执行。
- 字符串字面量：NUL 结尾、类型 `char *`，去重后放在镜像尾部。
- 指针运算：`&x`、`*p`、`p[i]`、`p->f`；`p + n` / `p - n` 按元素大小缩放（`void *` 不允许算术）。
- 函数：参数 int/char/指针、返回值 int/char/void、递归、前向调用；cdecl（参数右→左压栈，调用者清栈）。
- 语句：声明、赋值、`if/else`、`for`、`goto/label`、`return`、块。
- 表达式：`+ - * / %`、一元 `-`、比较、函数调用、成员访问 `s.f`、下标、括号、十进制/`0x`/字符字面量。
- 内联汇编：`asm("...")`，默认 Intel 语法；指令集与 `app/exCOM/app/asm.cpp` 一致
  （`nop/ret/int3/int/mov reg,imm32/xor reg,reg/inc/dec/add/sub/and/or/cmp reg,imm32/push imm32/pop reg`），
  另加 `mov reg,reg` 与 `mov reg,[base+disp]` / `mov [base+disp],reg`，便于包装系统调用；
  `\n` 分隔指令，`;` 起注释。
- `#include "NAME"` / `#include <NAME>`：先找源文件所在目录，再找 `B:\INCLUDE\`、
  `B:\SYSTEM\INCLUDE\`；同一文件每次编译只包含一次（无需 include guard）。

```c
struct point { int x; char c; };

int main() {
    struct point p;
    struct point *q = &p;
    char *s = "hello";

    q->x = 42;
    if (s[0] == 'h') return q->x;
    return 0;
}
```

## basiclib

[basiclib/basic.h](basiclib/basic.h) 是 header-only 的系统调用包装（`sys_print`、
`sys_open`、`sys_cluster_*`、`sys_alloc/free`、`sys_screen_*`、`syscall3` 等）。
所有指针/长度参数都是 `int`（cc 没有指针类型），返回值就是内核的 eax，不解析 CF。

```c
#include "basic.h"

int main() {
    int p;
    p = sys_alloc(64);
    if (p == 0) return 0;
    sys_free(p);
    return 1;
}
```

把 `basic.h` 复制到 `B:\INCLUDE\BASIC.H` 后即可 `#include "basic.h"`。
因为每个包含它的程序都会编译进全部包装函数，示例程序约 800 字节。

不支持：指针、数组、字符串、`&& || !`、赋值表达式、`break/continue`、初始化器、struct 赋值/传参/返回、函数原型。

## 输出格式

64 字节 exMZ 头 + 镜像：`image_base = 0x400000`、`entry = 0`、无重定位；
代码后接 BSS（全局变量），`memory_size` 由加载器清零。入口 `_start` 调用 `main`
后执行 `int $0x20`。

## 结构

| 文件 | 职责 |
| --- | --- |
| `src/lexer.*` `src/token.hpp` | 词法 |
| `src/parser.*` `src/parser_stmt.cpp` `src/parser_expr.cpp` | 语法与类型检查 |
| `src/types.*` `src/symbol.*` | 类型系统、符号/作用域 |
| `src/ast_*.hpp` | AST 节点（每个节点类型自己实现 emit） |
| `src/emitter.*` `src/gen.*` `src/gen_*.cpp` | 代码生成 |
| `src/exmz.*` | exMZ 头与写出 |

## 测试

`test/host.cpp` 是主机侧桩，可直接用 g++ 跑编译器前端/后端；`test/emu.py` 是
只覆盖 cc 生成指令的小型模拟器：

```bat
g++ -std=c++20 -I src -I ../../include -Dmain=cc_main -DCC_HOST src\*.cpp test\host.cpp -o test\cc_host.exe
test\cc_host.exe test\loop.c test\loop.exe
python test\emu.py test\loop.exe
```
