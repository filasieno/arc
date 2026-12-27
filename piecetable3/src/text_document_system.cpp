#include "piecetable3/text_document_system.hpp"
#include "text_document_system_store.hpp"

namespace piecetable3 {

bool text_document_system_init(TextDocumentSystem* sys) {
    if (sys == nullptr) return false;
    sys->gc_phase = 0;
    sys->grey_head = 0;
    sys->root_doc = 0;
    sys->root_walk = 0;
    sys->root_left = 0;
    sys->sweep_seg = 0;
    sys->sweep_off = 0;
    sys->compact_seg = 0;
    sys->compact_off = 0;
    sys->write_version = 0;
    return true;
}

}
