#include "pe/ast.hpp"
#include "pe/bta.hpp"
#include "pe/frontend.hpp"
#include "pe/ir.hpp"
#include "pe/ir_gen.hpp"
#include "pe/scope.hpp"
#include "pe/sym.hpp"

namespace pe {

static Void parse_error(ParseError* error, const Char* msg) noexcept {
    if (error == nullptr || error->message[0] != 0) return;
    U32 n = 0;
    while (msg[n] != 0 && n + 1u < sizeof(error->message)) {
        error->message[n] = msg[n];
        ++n;
    }
    error->message[n] = 0;
}

static Void attach_slots(Ast* ast) noexcept {
    for (U32 s = 0; s < ast->sprite_count; ++s) {
        ast->sprite_slot_begin[s] = 0;
        ast->sprite_slot_count[s] = 0;
    }
    U32 n = ast->slot_count;
    for (U32 i = 0; i < n; ++i) {
        U32 sprite_name = ast->slot_sprite[i];
        ast->slot_owner_name[i] = sprite_name;
        U32 sprite = ast_find_sprite(ast, sprite_name);
        ast->slot_sprite[i] = sprite;
        if (sprite != kNone) ast->sprite_slot_count[sprite] += 1;
    }
    ast->slots_indexed = 1;
}

Status parse_program(Ast* ast, Program* program, ScopeGraph* names, const Char* src, U32 len, ParseError* error) noexcept {
    if (ast == nullptr || program == nullptr || names == nullptr || src == nullptr) return Status::BadArg;
    if (error != nullptr) {
        error->line = 0;
        error->col = 0;
        error->message[0] = 0;
    }
    ast->names = names;
    Status pre = frontend_prescan_slots(ast, src, len, error);
    if (pre != Status::Ok) return pre;
    Status parsed = frontend_parse(ast, src, len, error);
    if (parsed != Status::Ok) return parsed;
    for (U32 s = 0; s < ast->sprite_count; ++s) {
        if (ast->sprite_param_count[s] == 0) {
            parse_error(error, "sprite must name a sprite class");
            return Status::Parse;
        }
        U32 class_name = ast->sprite_class[s];
        U32 cls = ast_find_class(ast, class_name);
        if (cls == kNone) {
            parse_error(error, "sprite must name a defined sprite class");
            return Status::Parse;
        }
        ast->sprite_class[s] = cls;
        ast->param_class[ast->sprite_param_begin[s]] = cls;
        for (U32 i = 1; i < ast->sprite_param_count[s]; ++i) {
            U32 at = ast->sprite_param_begin[s] + i;
            if (ast->param_type[at] != static_cast<U8>(AstType::Frame)) continue;
            U32 pcls = ast_find_class(ast, ast->param_class[at]);
            if (pcls == kNone) {
                parse_error(error, "frame argument must name a defined frame class");
                return Status::Parse;
            }
            ast->param_class[at] = pcls;
        }
    }
    attach_slots(ast);
    Status laid = ast_layout_classes(ast);
    if (laid != Status::Ok) return laid;
    Status named = scope_build(ast, error);
    if (named != Status::Ok) return named;
    Status ast_checked = ast_typecheck(ast, error);
    if (ast_checked != Status::Ok) return ast_checked;
    Status generated = ir_gen(ast, program, error);
    if (generated != Status::Ok) return generated;
#if defined(PE_DEBUG)
    Status checked = ir_typecheck(program, error);
    if (checked != Status::Ok) return checked;
#endif
    Status timed = program_bta(program, error);
    if (timed != Status::Ok) return timed;
    U32 main_name = program->syms == nullptr ? kNone : sym_find(program->syms, "main", 4).off;
    program->main_sprite = program_find_sprite(program, main_name);
    return program_validate(program);
}

} // namespace pe
