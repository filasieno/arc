#include "store/store_commit.hpp"
#include "textdoc/store.hpp"
#include "textdoc/utf8.hpp"
#include "store/types.hpp"
#include "store/support.hpp"
#include "store/piece_tree.hpp"
#include "store/line_tree.hpp"

#include <string.h>

namespace textdoc {

Status store_commit(ArcState* state, TextDocId id) {
    Store* store = S(state);
    Doc* doc = find_doc(store, id);
    if (!doc || !store->persist) return Status::Failed;
    DocVer* ver = current(doc);
    if (!ver) return Status::Failed;
    store->last_version = ver->version;
    return Status::Ok;
}

}
