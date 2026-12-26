#include "pe/api.hpp"
#include "pe/ast.hpp"
#include "pe/frontend.hpp"
#include "pe/ir_gen.hpp"
#include "pe/scope.hpp"
#include "pe/sym.hpp"

#include <gtest/gtest.h>

TEST(Sym, InternIdentityAndInternOrder) {
    pe::Arena arena{};
    ASSERT_EQ(pe::arena_create(&arena, 1u << 16), pe::Status::Ok);
    pe::SymTab* tab = pe::sym_alloc(&arena);
    ASSERT_EQ(pe::sym_init(tab, &arena), pe::Status::Ok);
    pe::SymId a = pe::sym_intern(tab, "alpha", 5);
    pe::SymId b = pe::sym_intern(tab, "alpha", 5);
    pe::SymId c = pe::sym_intern(tab, "beta", 4);
    EXPECT_TRUE(pe::sym_eq(a, b));
    EXPECT_FALSE(pe::sym_eq(a, c));
    EXPECT_FALSE(pe::sym_none(a));
    EXPECT_EQ(pe::sym_len(tab, a), 5u);
    EXPECT_EQ(pe::sym_text(tab, a)[0], 'a');
    EXPECT_TRUE(pe::sym_eq(pe::sym_first(tab), a));
    EXPECT_TRUE(pe::sym_eq(pe::sym_next(tab, a), c));
    EXPECT_TRUE(pe::sym_eq(pe::sym_find(tab, "beta", 4), c));
    pe::arena_destroy(&arena);
}

TEST(Sym, HashmapGrowthKeepsIdentity) {
    pe::Arena arena{};
    ASSERT_EQ(pe::arena_create(&arena, 1u << 20), pe::Status::Ok);
    pe::SymTab* tab = pe::sym_alloc(&arena);
    ASSERT_EQ(pe::sym_init(tab, &arena), pe::Status::Ok);
    pe::SymId first{};
    pe::U32 n = 0;
    for (pe::U32 i = 0; i < 64; ++i) {
        char buf[16];
        buf[0] = 'n';
        buf[1] = static_cast<char>('0' + (i / 10u));
        buf[2] = static_cast<char>('0' + (i % 10u));
        pe::SymId id = pe::sym_intern(tab, buf, 3);
        ASSERT_FALSE(pe::sym_none(id));
        if (i == 0) first = id;
        ++n;
    }
    EXPECT_TRUE(pe::sym_eq(pe::sym_intern(tab, "n00", 3), first));
    EXPECT_TRUE(pe::sym_eq(pe::sym_first(tab), first));
    pe::U32 seen = 0;
    for (pe::SymId id = pe::sym_first(tab); !pe::sym_none(id); id = pe::sym_next(tab, id)) ++seen;
    EXPECT_EQ(seen, n);
    pe::arena_destroy(&arena);
}

TEST(AstIr, TypecheckWithoutIrThenGen) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let int x = 1 + 2;\n"
                      "  halt x;\n"
                      "}\n";
    ASSERT_EQ(pe::frontend_prescan_slots(state, src, pe::cstr_len(src), nullptr), pe::Status::Ok);
    ASSERT_EQ(pe::frontend_parse(state, src, pe::cstr_len(src), nullptr), pe::Status::Ok);
    pe::AstSpriteId sprite = pe::ast_sprite_first(pe::arc_ast(state));
    ASSERT_FALSE(pe::ast_sprite_none(sprite));
    EXPECT_TRUE(pe::ast_sprite_none(pe::ast_next_sprite(pe::arc_ast(state), sprite)));
    pe::AstClassId cls = pe::ast_find_class(pe::arc_ast(state), pe::sym_find(pe::ast_syms(pe::arc_ast(state)), "stream", 6));
    ASSERT_FALSE(pe::ast_class_none(cls));
    pe::ast_set_sprite_class(pe::arc_ast(state), sprite, cls);
    pe::AstParamId param = pe::ast_sprite_param_first(pe::arc_ast(state), sprite);
    pe::ast_set_param_class(pe::arc_ast(state), param, cls);
    pe::ast_index_slots(pe::arc_ast(state));
    ASSERT_EQ(pe::ast_layout_classes(state, pe::arc_ast(state)), pe::Status::Ok);
    ASSERT_EQ(pe::scope_build(state, nullptr), pe::Status::Ok);
    ASSERT_EQ(pe::ast_typecheck(state, nullptr), pe::Status::Ok);
    ASSERT_EQ(pe::ir_gen(state, nullptr), pe::Status::Ok);
    EXPECT_FALSE(pe::ir_stmt_none(pe::ir_stmt_first(pe::arc_program(state))));
    pe::IrSpriteId ir_sprite = pe::ir_sprite_first(pe::arc_program(state));
    ASSERT_FALSE(pe::ir_sprite_none(ir_sprite));
    EXPECT_TRUE(pe::ir_sprite_none(pe::ir_next_sprite(pe::arc_program(state), ir_sprite)));
    pe::SymId main_name = pe::sym_find(pe::program_syms(pe::arc_program(state)), "main", 4);
    EXPECT_FALSE(pe::ir_sprite_none(pe::program_find_sprite(pe::arc_program(state), main_name)));
    pe::arc_close(state);
}
