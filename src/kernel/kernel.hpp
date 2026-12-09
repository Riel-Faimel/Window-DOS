#include <global/type.hpp>
extern "C" {
    void LoaderMain();
}

#define ArchitectureDetail

// kernel modes
#include <global/init.hpp>
#include <global/macro.hpp>
#include <startinfo>
#include <thread>
#include <exception>
#include <arch/cpu.hpp>
#include <id/id.hpp>
#include <mm/mm.hpp>
#include <mm/krnlheap.hpp>
#include <PDS/pds.hpp>
#include <KrnlObjMgr/kom.hpp>
#include <SrvDevMgr/dls.hpp>
#include <SrvDevMgr/SDM.hpp>
#include <SrvDevMgr/SM.hpp>
#include <TaskMgr/TM.hpp>
#include <drv/kmod.hpp>
#include <svm/svm.hpp>
#include <basicshell/bs.hpp>
#include <WM/wm.hpp>
#include <perf/perftest.hpp>