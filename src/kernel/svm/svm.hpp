#ifndef __kernel_svm_svm_hpp
#define __kernel_svm_svm_hpp

#include <global/type.hpp>
#include <interface/svm/op.hpp>
#include <interface/svm/data.hpp>

// !!!force: never in namespace svm, must in global
class SysVMThread {
public:
    static constexpr unsigned stack_max = 64;
    static constexpr unsigned reg_max = 4;

    SysVMThread();

    /** 清栈、清寄存器，并释放栈上结果描述符指向的数组。*/
    void reset();

    void  push(svm::Value v);
    svm::Value pop();

    /** Ref -> 栈槽位置，Reg -> 寄存器位置；其它返回 nullptr。*/
    svm::Value *slot_of(const svm::Value &where);

    /** 取值：位置解一层引用，其它原样。*/
    svm::Value value_of(const svm::Value &v);

private:
    svm::Value stack[stack_max];
    unsigned sp = 0;
    svm::Value reg[reg_max];

    friend class SysVM;
};

/**
 * 指令执行器。无状态：不持有栈、不持有寄存器，只认指令和容许数据。
 */
class SysVM {
public:
    SysVM();

    /**
     * 分配一份执行状态。调用之后由调用者持有：用完自己 delete。
     */
    SysVMThread *create_thread();

    /**
     * 在 th 上执行一段指令。成功时结果指针留在 SysVMThread 栈上，
     * 调用者用 pop() 取出；失败时返回 false 并 reset() 清理结果。
     */
    bool run(SysVMThread &th, const svm::ShellNode &node);

private:
    bool exec(SysVMThread &th, const svm::Insn &in);
};

/** 内核里唯一的那个 VM（Kernel 构造时设好）。 */
extern SysVM *sysvm;

#endif