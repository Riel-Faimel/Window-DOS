#include "imm.hpp"
#include "phy.hpp"
#include <global/new.hpp>
#include <global/init.hpp>
#include <arch/cpu.hpp>

using namespace mem;

namespace {

class MemSpaceNodePool {
    static constexpr size_t NodeSize = 32u;
    static constexpr size_t PageSize = 4096u;
    static constexpr size_t NodesPerPage = PageSize / NodeSize;

    struct FreeNode {
        FreeNode *next;
    };

    FreeNode *free_list = nullptr;

public:
    static_assert(PageSize % NodeSize == 0u);

    void *alloc() {
        if (!free_list) {
            for (auto pkg : physicalpage.aloc(PageNum{1}, true)) {
                auto *base = static_cast<u8 *>(
                    static_cast<void *>(pkg.base)
                );
                if (!base) break;

                for (size_t i = 0; i < NodesPerPage; ++i) {
                    auto *node = reinterpret_cast<FreeNode *>(
                        base + i * NodeSize
                    );
                    node->next = free_list;
                    free_list = node;
                }
                break;
            }
        }

        if (!free_list) return nullptr;
        FreeNode *node = free_list;
        free_list = node->next;
        return node;
    }

    void dlloc(void *ptr) {
        if (!ptr) return;
        auto *node = static_cast<FreeNode *>(ptr);
        node->next = free_list;
        free_list = node;
    }
} pool;

}
