# app/issue —— 内核侧问题记录

这里只记录 **exCOM 应用侧无法自行解决、需要内核/驱动/加载器配合** 的问题。
应用自身的 bug 直接改 `app/exCOM/`，不要开到这里。

## 什么算内核侧问题

- 系统调用（`int 0x2f`）的编号、参数、返回值、失败语义与 `app/exCOM/include/syscall.hpp` 不一致
- 流（kbd / mouse / 其它设备流）的数据格式、阻塞语义、丢失事件
- 簇（cluster）与文件系统的行为：创建、删除、list 记录格式、写入越界、大小字段
- 屏幕服务：窗口创建、`screen_info`、`screen_flush` 的区域/格式、`screen_wait` 的帧语义
- 程序加载：exCOM 头解析、`argc/argv` 传递、`.bss` 清零、地址空间与 `alloc/free`
- 线程与进程：`exec`、`wait`、退出、异常终止、调度导致的卡死
- 硬件驱动：键盘扫描码、鼠标包、VGA 模式切换等

## 怎么写

1. 复制 `TEMPLATE.md` 为 `NNNN-短标题.md`，编号从 `0001` 递增，不复用。
2. 一条 issue 只描述一个问题，标题写现象而不是猜测的原因。
3. 必须给出可复现步骤，最好附上最小测试程序（放进 `app/exCOM/test/` 并在正文里注明）。
4. 写清楚对 app 的影响，以及 app 侧现在的临时绕过方式（如果有）。
5. 状态由维护者在文件头更新：`open` / `confirmed` / `fixed` / `wontfix`。

## 现状

暂无记录。
