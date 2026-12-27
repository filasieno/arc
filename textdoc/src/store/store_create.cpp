#include "store/store_create.hpp"
#include "textdoc/store.hpp"
#include "textdoc/utf8.hpp"
#include "store/types.hpp"
#include "store/support.hpp"
#include "store/piece_tree.hpp"
#include "store/line_tree.hpp"

#include <string.h>

namespace textdoc {

Store* store_create(ArcState* state) {
    Arena* arena = arc_state_arena(state);
    Store* store = (Store*)arena_alloc(arena, sizeof(Store), 16);
    memset(store, 0, sizeof(Store));
    store->state = state;
    store->arena = arena;
    store->node_free = (U32*)arena_alloc(arena, sizeof(U32) * 1024, 4);
    store->node_free_cap = 1024;
    store->segment_free = (U32*)arena_alloc(arena, sizeof(U32) * 64, 4);
    store->record_free = (U32*)arena_alloc(arena, sizeof(U32) * 64, 4);
    store->record_free_cap = 64;
    store->persist = 1;
    return store;
}

}
