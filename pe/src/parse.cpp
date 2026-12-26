#include "pe/api.hpp"
#include "pe/bta.hpp"
#include "pe/frontend.hpp"
#include "pe/ir.hpp"
#include "pe/ir_gen.hpp"
#include "pe/scope.hpp"
#include "pe/sym.hpp"

namespace pe {

Status parse_program(ArcState* st, const Char* src, U32 len) noexcept {
    if (st == nullptr || src == nullptr) return Status::BadArg;
    ParseError* error = &st->error;
    error->line = 0;
    error->col = 0;
    error->message[0] = 0;
    ast_set_names(&st->ast, &st->scopes);
    Status pre = frontend_prescan_slots(st, src, len, error);
    if (pre != Status::Ok) return pre;
    Status parsed = frontend_parse(st, src, len, error);
    if (parsed != Status::Ok) return parsed;
    Status linked = frontend_link(st, error);
    if (linked != Status::Ok) return linked;
    Status named = scope_build(st, error);
    if (named != Status::Ok) return named;
    Status ast_checked = ast_typecheck(st, error);
    if (ast_checked != Status::Ok) return ast_checked;
    Status generated = ir_gen(st, error);
    if (generated != Status::Ok) return generated;
#if defined(PE_DEBUG)
    Status checked = ir_typecheck(st, &st->program, error);
    if (checked != Status::Ok) return checked;
#endif
    Status timed = program_bta(st, error);
    if (timed != Status::Ok) return timed;
    SymId main_name = program_syms(&st->program) == nullptr ? SymId{0xffffffffu} : sym_find(program_syms(&st->program), "main", 4);
    ir_set_main_sprite(&st->program, program_find_sprite(&st->program, main_name));
    return program_validate(&st->program);
}

} // namespace pe
