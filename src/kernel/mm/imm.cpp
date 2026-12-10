#pragma GCC optimize("O3")
#include "_imm.hpp"

InitPriority(init_order::memory) ImageMemoryManager imagememorymanager;

void *ImageMemoryManager::MemSpaceNode::operator new(size_t) { return pool.alloc(); }
void ImageMemoryManager::MemSpaceNode::operator delete(void *ptr) { pool.dlloc(ptr); }

ImageMemoryManager::ImageMemoryManager():
imu_l{arch::IMMModMap}, root{.sr{
    .map_l = nullptr,
    .local = nullptr,
    .fa_n = nullptr,
    .next = nullptr,
    .son_l = nullptr,
    .mod = ProtectMod::non_protect_non_map,
}} {}
void ImageMemoryManager::append_cpu(arch::CPU &cpu, ProtectMod mod) {
    if (cpu.get_mod() == mod) return;
    imu_l[mod]->onmod(imu_l[cpu.get_mod()]);
    cpu.set_mod(mod);
}
MemSpace ImageMemoryManager::alloc(MemSpace parent, ProtectMod mod) {
    parent = real(parent);

    ImageMemoryUnit *unit = imu_l[mod];
    if (!unit) return {};
    auto &fa_node = static_cast<MemSpaceNode *>(parent.data)->sr;

    mem::LocalMemSpace *local = unit->alloc();
    if (!local) return {};

    auto *node = static_cast<MemSpaceNode *>(pool.alloc());
    if (!node) {
        unit->dlloc(local);
        return {};
    }

    new (&node->sr) MemSpaceNode::SpaceRecord {
        .map_l = nullptr,
        .local = local,
        .fa_n = &fa_node,
        .next = fa_node.son_l,
        .son_l = nullptr,
        .mod = mod,
    };
    fa_node.son_l = &node->sr;
    return MemSpace{node, local};
}

LocalMemSpace *ImageMemoryManager::resolve(MemSpace ms) {
    ms = real(ms);

    auto &space = static_cast<MemSpaceNode *>(ms.data)->sr;
    ImageMemoryUnit *unit = imu_l[space.mod];
    if (!unit) return nullptr;

    return unit->resolve(MemSpace{ms.data, space.local});
}

void ImageMemoryManager::dlloc(MemSpace ms) {
    ms = real(ms);
    if (ms.data == &root) return;

    auto &space = static_cast<MemSpaceNode *>(ms.data)->sr;

    for (auto *at = current; at; at = at->fa_n)
        if (at == &space) return;

    while (space.son_l) {
        auto *child = space.son_l;
        dlloc(MemSpace{reinterpret_cast<MemSpaceNode *>(child)});
    }

    while (space.map_l) {
        auto *record = space.map_l;
        space.map_l = record->next;

        ImageMemoryUnit *unit = imu_l[record->mod];
        if (unit) unit->unmap(space.local, record->local);
        pool.dlloc(record);
    }

    ImageMemoryUnit *unit = imu_l[space.mod];
    if (unit) unit->dlloc(space.local);

    auto *parent = space.fa_n;
    if (parent) {
        auto **link = &parent->son_l;
        while (*link && *link != &space) link = &(*link)->next;
        if (*link) *link = space.next;
    }

    pool.dlloc(&space);
}
bool ImageMemoryManager::map_prepare(
    MemSpaceNode &node, const ImageMemoryMap &mmap,
    MemSpaceNode::MapRecord **root_record
) {
    auto *record = static_cast<MemSpaceNode *>(pool.alloc());
    if (!record) return false;

    new (&record->mr) MemSpaceNode::MapRecord{
        .data = mmap,
        .local = nullptr,
        .next = node.sr.map_l,
        .mod = node.sr.mod,
    };
    node.sr.map_l = &record->mr;
    if (!*root_record) *root_record = &record->mr;

    for (auto *child = node.sr.son_l; child; child = child->next) {
        if (!map_prepare(
            *reinterpret_cast<MemSpaceNode *>(child), mmap, root_record
        )) return false;
    }
    return true;
}

bool ImageMemoryManager::map_one(
    MemSpaceNode &node, const ImageMemoryMap &mmap, mem::MemAttr attr
) {
    ImageMemoryUnit *unit = imu_l[node.sr.mod];
    LocalImageMemoryMap *local = unit
        ? unit->map(node.sr.local, mmap, attr)
        : nullptr;
    ProtectMod used = node.sr.mod;

    if (!local && node.sr.mod != ProtectMod::defaul_) {
        ImageMemoryUnit *def = imu_l[ProtectMod::defaul_];
        local = def ? def->map(node.sr.local, mmap, attr) : nullptr;
        used = ProtectMod::defaul_;
    }
    if (!local) return false;

    for (auto *record = node.sr.map_l; record; record = record->next) {
        if (!(record->data == mmap)) continue;
        record->local = local;
        record->mod = used;
        break;
    }

    for (auto *child = node.sr.son_l; child; child = child->next) {
        if (!map_one(
            *reinterpret_cast<MemSpaceNode *>(child), mmap, attr
        )) return false;
    }
    return true;
}

void ImageMemoryManager::unmap_tree(
    MemSpaceNode &node, const ImageMemoryMap &mmap
) {
    auto **link = &node.sr.map_l;
    while (*link) {
        auto *record = *link;
        if (!(record->data == mmap)) {
            link = &record->next;
            continue;
        }

        *link = record->next;

        ImageMemoryUnit *unit = imu_l[record->mod];
        if (unit) unit->unmap(node.sr.local, record->local);

        pool.dlloc(record);
    }

    for (auto *child = node.sr.son_l; child; child = child->next) {
        unmap_tree(*reinterpret_cast<MemSpaceNode *>(child), mmap);
    }
}

MapHandle ImageMemoryManager::map(MemSpace ms, ImageMemoryMap mmap, mem::MemAttr attr) {
    ms = real(ms);

    MemSpaceNode::MapRecord *root_record = nullptr;

    if (!map_prepare(*static_cast<MemSpaceNode *>(ms.data), mmap, &root_record)) {
        unmap_tree(*static_cast<MemSpaceNode *>(ms.data), mmap);
        return {};
    }

    if (!map_one(*static_cast<MemSpaceNode *>(ms.data), mmap, attr)) {
        unmap_tree(*static_cast<MemSpaceNode *>(ms.data), mmap);
        return {};
    }

    return MapHandle{root_record};
}
void ImageMemoryManager::unmap(MemSpace ms, MapHandle handle) {
    if (!handle.data) return;
    ms = real(ms);

    auto *target = static_cast<MemSpaceNode::MapRecord *>(handle.data);
    unmap_tree(*static_cast<MemSpaceNode *>(ms.data), target->data);
}

void ImageMemoryManager::move(MemSpace ms, ProtectMod from, ProtectMod to) {
    ms = real(ms);
    auto &space = static_cast<MemSpaceNode *>(ms.data)->sr;
    if (space.mod != from) return;

    ImageMemoryUnit *old_unit = imu_l[from];
    ImageMemoryUnit *new_unit = imu_l[to];
    if (!old_unit || !new_unit || old_unit == new_unit) return;

    // 1. 为新空间准备 local
    mem::LocalMemSpace *new_space = new_unit->alloc();
    if (!new_space) return;

    rtl::array<mem::LocalImageMemoryMap *> new_locals;

    // 2. 把所有映射复制到新空间；任意失败则回滚
    for (auto *record = space.map_l; record; record = record->next) {
        auto *new_local = new_unit->map(new_space, record->data, MemAttr{});
        if (!new_local) {
            for (auto *undo : new_locals) {
                new_unit->unmap(new_space, undo);
            }
            new_unit->dlloc(new_space);
            return;
        }
        new_locals.append(new_local);
    }

    // 3. 新映射全部成功后再切换
    size_t i = 0;
    for (auto *record = space.map_l; record; record = record->next) {
        old_unit->unmap(space.local, record->local);
        record->local = new_locals[i++];
        record->mod = to;
    }
    old_unit->dlloc(space.local);

    space.local = new_space;
    space.mod = to;
}

MemSpace ImageMemoryManager::real(MemSpace ms) {
    if (ms.is_current()) return MemSpace{static_cast<void *>(current)};
    if (!ms.data) return MemSpace{&root};
    return ms;
}

bool ImageMemoryManager::enter(MemSpace child) {
    child = real(child);
    if (child.data == &root) return false;

    auto &node = static_cast<MemSpaceNode *>(child.data)->sr;

    MemSpaceNode::SpaceRecord *path[level_max];
    unsigned steps = 0;
    for (auto *at = &node; at && at != current; at = at->fa_n) {
        if (steps == level_max) return false;
        path[steps++] = at;
    }
    if (!steps || path[steps - 1]->fa_n != current) return false;
    if (depth + steps > level_max) return false;

    for (unsigned i = steps; i-- > 0;) {
        MemSpaceNode::SpaceRecord *step = path[i];
        ImageMemoryUnit *unit = imu_l[step->mod];
        if (!unit) {
            back();
            return false;
        }

        unit->enter(step->local);
        levels[depth].prev = current;
        levels[depth].group = (i == steps - 1);
        ++depth;

        current = step;
    }
    return true;
}

void ImageMemoryManager::back() {
    while(1) {
        if (!depth) return;

        --depth;
        ImageMemoryUnit *unit = imu_l[current->mod];
        MemSpaceNode::SpaceRecord *prev = levels[depth].prev
            ? levels[depth].prev
            : &root.sr;

        if (unit) unit->enter(prev->local);

        const bool group = levels[depth].group;
        current = prev;
        levels[depth].prev = nullptr;
        levels[depth].group = false;

        if (group) return;
    }
}
