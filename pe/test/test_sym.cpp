#include "pe/api.hpp"
#include "pe/ast.hpp"
#include "pe/frontend.hpp"
#include "pe/ir_gen.hpp"
#include "pe/scope.hpp"
#include "pe/sym.hpp"

#include <gtest/gtest.h>

TEST(Sym, InternIdentityAndPrefixLayout) {
    pe::Arena arena{};
    ASSERT_EQ(pe::arena_create(&arena, 1u << 16), pe::Status::Ok);
    pe::SymTab tab{};
    ASSERT_EQ(pe::sym_init(&tab, &arena), pe::Status::Ok);
    pe::SymId a = pe::sym_intern(&tab, "alpha", 5);
    pe::SymId b = pe::sym_intern(&tab, "alpha", 5);
    pe::SymId c = pe::sym_intern(&tab, "beta", 4);
    EXPECT_EQ(a.off, b.off);
    EXPECT_NE(a.off, c.off);
    EXPECT_NE(a.off, pe::id_none());
    EXPECT_GE(a.off, 8u);
    EXPECT_EQ(pe::sym_len(&tab, a), 5u);
    EXPECT_EQ(pe::sym_text(&tab, a)[0], 'a');
    EXPECT_EQ(pe::sym_index(&tab, a), 0u);
    EXPECT_EQ(pe::sym_index(&tab, c), 1u);
    EXPECT_EQ(pe::sym_find(&tab, "beta", 4).off, c.off);
    pe::arena_destroy(&arena);
}

TEST(Sym, HashmapGrowthKeepsOffsets) {
    pe::Arena arena{};
    ASSERT_EQ(pe::arena_create(&arena, 1u << 20), pe::Status::Ok);
    pe::SymTab tab{};
    ASSERT_EQ(pe::sym_init(&tab, &arena), pe::Status::Ok);
    pe::U32 first = pe::id_none();
    for (pe::U32 i = 0; i < 64; ++i) {
        char buf[16];
        buf[0] = 'n';
        buf[1] = static_cast<char>('0' + (i / 10u));
        buf[2] = static_cast<char>('0' + (i % 10u));
        pe::SymId id = pe::sym_intern(&tab, buf, 3);
        ASSERT_NE(id.off, pe::id_none());
        if (i == 0) first = id.off;
        EXPECT_EQ(pe::sym_index(&tab, id), i);
    }
    EXPECT_EQ(pe::sym_intern(&tab, "n00", 3).off, first);
    EXPECT_EQ(pe::sym_index(&tab, pe::sym_from_off(first)), 0u);
    EXPECT_EQ(tab.sym_count, 64u);
    pe::arena_destroy(&arena);
}

TEST(AstIr, TypecheckWithoutIrThenGen) {
    pe::ArcState state{};
    ASSERT_EQ(pe::arc_open(&state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let int x = 1 + 2;\n"
                      "  halt x;\n"
                      "}\n";
    ASSERT_EQ(pe::frontend_prescan_slots(&state, src, pe::cstr_len(src), nullptr), pe::Status::Ok);
    ASSERT_EQ(pe::frontend_parse(&state, src, pe::cstr_len(src), nullptr), pe::Status::Ok);
    ASSERT_EQ(state.ast.sprite_count, 1u);
    pe::AstClassId cls = pe::ast_find_class(&state.ast, pe::sym_find(&state.syms, "stream", 6));
    ASSERT_FALSE(pe::ast_class_none(cls));
    pe::AstSpriteId sprite = pe::ast_sprite_first(&state.ast);
    pe::ast_set_sprite_class(&state.ast, sprite, cls);
    pe::AstParamId param = pe::ast_sprite_param_first(&state.ast, sprite);
    pe::ast_set_param_class(&state.ast, param, cls);
    state.ast.slots_indexed = 1;
    ASSERT_EQ(pe::ast_layout_classes(&state.ast), pe::Status::Ok);
    ASSERT_EQ(pe::scope_build(&state, nullptr), pe::Status::Ok);
    ASSERT_EQ(pe::ast_typecheck(&state, nullptr), pe::Status::Ok);
    ASSERT_EQ(pe::ir_gen(&state, nullptr), pe::Status::Ok);
    EXPECT_EQ(state.program.stmt_count > 0u, true);
    EXPECT_EQ(state.program.sprite_count, 1u);
    pe::SymId main_name = pe::sym_find(&state.syms, "main", 4);
    EXPECT_FALSE(pe::ir_sprite_none(pe::program_find_sprite(&state.program, main_name)));
    pe::arc_close(&state);
}
