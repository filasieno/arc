#include "store/store_form.hpp"
#include "textdoc/store.hpp"
#include "textdoc/utf8.hpp"
#include "store/types.hpp"
#include "store/support.hpp"
#include "store/piece_tree.hpp"
#include "store/line_tree.hpp"

#include <string.h>

namespace textdoc {

DocForm store_form(ArcState* state, TextDocId id) {
    DocVer* ver = current(find_doc(S(state), id));
    return ver ? ver->form : DocForm::Empty;
}

}
