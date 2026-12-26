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
    pe::Arena arena{};
    ASSERT_EQ(pe::arena_create(&arena, 1u << 20), pe::Status::Ok);
    pe::SymTab tab{};
    ASSERT_EQ(pe::sym_init(&tab, &arena), pe::Status::Ok);
    pe::AstState ast{};
    pe::ScopeGraph names{};
    ASSERT_EQ(pe::ast_init(&ast, &arena, &tab), pe::Status::Ok);
    ast.names = &names;
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let int x = 1 + 2;\n"
                      "  halt x;\n"
                      "}\n";
    ASSERT_EQ(pe::frontend_prescan_slots(&ast, src, pe::cstr_len(src), nullptr), pe::Status::Ok);
    ASSERT_EQ(pe::frontend_parse(&ast, src, pe::cstr_len(src), nullptr), pe::Status::Ok);
    ASSERT_EQ(ast.sprite_count, 1u);
    pe::U32 cls = pe::ast_find_class(&ast, pe::sym_find(&tab, "stream", 6)).idx;
    ASSERT_NE(cls, pe::id_none());
    ast.sprite_class[0] = cls;
    ast.param_class[ast.sprite_param_begin[0]] = cls;
    ast.slots_indexed = 1;
    ASSERT_EQ(pe::ast_layout_classes(&ast), pe::Status::Ok);
    ASSERT_EQ(pe::scope_build(&ast, nullptr), pe::Status::Ok);
    ASSERT_EQ(pe::ast_typecheck(&ast, nullptr), pe::Status::Ok);
    pe::Program program{};
    ASSERT_EQ(pe::program_init(&program, &arena, &tab), pe::Status::Ok);
    ASSERT_EQ(pe::ir_gen(&ast, &program, nullptr), pe::Status::Ok);
    EXPECT_EQ(program.stmt_count > 0u, true);
    EXPECT_EQ(program.sprite_count, 1u);
    pe::SymId main_name = pe::sym_find(&tab, "main", 4);
    EXPECT_EQ(pe::program_find_sprite(&program, main_name).idx, 0u);
    pe::arena_destroy(&arena);
}
