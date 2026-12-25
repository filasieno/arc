#pragma once

#include "pe/mem.hpp"

namespace pe {

struct AvlNode {
    U32 key;
    U32 addr;
    U32 left;
    U32 right;
    U32 height;
};

struct AvlTree {
    Arena* arena;
    AvlNode* nodes;
    U32 count;
    U32 cap;
};

Status avl_init(AvlTree* tree, Arena* arena) noexcept;
U32 avl_find(const AvlTree* tree, U32 root, U32 key) noexcept;
Status avl_insert(AvlTree* tree, U32 root, U32 key, U32 addr, U32* next_root) noexcept;

} // namespace pe
