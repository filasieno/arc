#include "pe/api.hpp"
#include "pe/env.hpp"
#include "pe/piece.hpp"
#include "pe/sym.hpp"

#include <cstring>
#include <gtest/gtest.h>

TEST(Env, InsertKeepsPreviousRoot) {
    pe::Arena arena{};
    ASSERT_EQ(pe::arena_create(&arena, 1u << 16), pe::Status::Ok);
    pe::SymTab* tab = pe::sym_alloc(&arena);
    ASSERT_EQ(pe::sym_init(tab, &arena), pe::Status::Ok);
    pe::SymId a = pe::sym_intern(tab, "a", 1);
    pe::SymId b = pe::sym_intern(tab, "b", 1);
    pe::Env* env = pe::env_alloc(&arena);
    ASSERT_EQ(pe::env_init(env, &arena), pe::Status::Ok);
    pe::EnvRoot root0 = pe::env_root_none();
    pe::EnvRoot root1 = pe::env_root_none();
    pe::EnvRoot root2 = pe::env_root_none();
    pe::PieceTable* table = pe::piece_alloc(&arena);
    ASSERT_EQ(pe::piece_init(table, &arena), pe::Status::Ok);
    pe::PieceRoot piece{};
    pe::PieceAddr addr_a{};
    pe::PieceAddr addr_b{};
    ASSERT_EQ(pe::piece_push(table, piece, pe::Cell{10, 0}, &piece, &addr_a), pe::Status::Ok);
    ASSERT_EQ(pe::piece_push(table, piece, pe::Cell{20, 0}, &piece, &addr_b), pe::Status::Ok);
    ASSERT_EQ(pe::env_insert(env, root0, pe::env_key_sym(a), pe::store_addr_piece(addr_a), &root1), pe::Status::Ok);
    ASSERT_EQ(pe::env_insert(env, root1, pe::env_key_sym(b), pe::store_addr_piece(addr_b), &root2), pe::Status::Ok);
    EXPECT_TRUE(pe::env_find(env, root1, pe::env_key_sym(a)) == pe::store_addr_piece(addr_a));
    EXPECT_TRUE(pe::store_addr_none(pe::env_find(env, root1, pe::env_key_sym(b))));
    EXPECT_TRUE(pe::env_find(env, root2, pe::env_key_sym(b)) == pe::store_addr_piece(addr_b));
    pe::arena_destroy(&arena);
}

TEST(Mem, ArenaAllocReturnsZeroedBytes) {
    pe::Arena arena{};
    ASSERT_EQ(pe::arena_create(&arena, 1u << 16), pe::Status::Ok);
    pe::U8* first = static_cast<pe::U8*>(pe::arena_alloc(&arena, 32, 1));
    ASSERT_NE(first, nullptr);
    for (pe::U32 i = 0; i < 32; ++i) first[i] = 0xff;
    pe::U8* second = static_cast<pe::U8*>(pe::arena_alloc(&arena, 32, 1));
    ASSERT_NE(second, nullptr);
    for (pe::U32 i = 0; i < 32; ++i) EXPECT_EQ(second[i], 0);
    pe::arena_destroy(&arena);
}

TEST(Piece, GrowthZerosNewCells) {
    pe::Arena arena{};
    ASSERT_EQ(pe::arena_create(&arena, 1u << 16), pe::Status::Ok);
    pe::PieceTable* table = pe::piece_alloc(&arena);
    ASSERT_EQ(pe::piece_init(table, &arena), pe::Status::Ok);
    pe::PieceRoot root{};
    pe::PieceAddr addr{};
    for (pe::U32 i = 0; i < 20; ++i) {
        ASSERT_EQ(pe::piece_push(table, root, pe::Cell{static_cast<pe::I64>(i + 1), 1}, &root, &addr), pe::Status::Ok);
    }
    pe::Cell grown{};
    ASSERT_EQ(pe::piece_get(table, root, addr, &grown), pe::Status::Ok);
    EXPECT_EQ(grown.data, 20);
    ASSERT_EQ(pe::piece_load_text(table, "abcd", 4), pe::Status::Ok);
    pe::Cell loaded{};
    ASSERT_EQ(pe::piece_get(table, pe::piece_table_root(table), pe::piece_addr_begin(), &loaded), pe::Status::Ok);
    EXPECT_EQ(loaded.data, static_cast<pe::I64>('a'));
    pe::arena_destroy(&arena);
}

TEST(Print, PreviousPrintSurvivesLaterPrint) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  halt 1;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Printer* printer = pe::printer_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::print_open(printer, pe::arc_arena(state)), pe::Status::Ok);
    ASSERT_EQ(pe::print_program(state, pe::arc_program(state), printer), pe::Status::Ok);
    pe::PieceRoot first_root = pe::print_root(printer);
    char first[512];
    pe::U32 first_len = 0;
    ASSERT_EQ(pe::print_flatten(printer, first_root, first, sizeof(first), &first_len), pe::Status::Ok);
    ASSERT_EQ(pe::print_division(state, pe::arc_program(state), printer), pe::Status::Ok);
    char again[512];
    pe::U32 again_len = 0;
    ASSERT_EQ(pe::print_flatten(printer, pe::print_saved_root(printer), again, sizeof(again), &again_len), pe::Status::Ok);
    EXPECT_EQ(again_len, first_len);
    EXPECT_EQ(std::memcmp(first, again, first_len), 0);
    pe::arc_close(state);
}

TEST(Parse, SourceCopySurvivesCallerMutation) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    char src[] = "class stream;\n"
                 "sprite main(stream frame) {\n"
                 "  halt 3;\n"
                 "}\n";
    pe::U32 n = pe::cstr_len(src);
    ASSERT_EQ(pe::arc_load(state, src, n), pe::Status::Ok) << pe::arc_error(state)->message;
    src[0] = 'X';
    char kept[128];
    pe::U32 kept_len = 0;
    ASSERT_EQ(pe::arc_source(state, pe::arc_source_root(state), kept, sizeof(kept), &kept_len), pe::Status::Ok);
    EXPECT_EQ(kept[0], 'c');
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 3);
    pe::arc_close(state);
}

TEST(Piece, WriteKeepsPreviousVersion) {
    pe::Arena arena{};
    ASSERT_EQ(pe::arena_create(&arena, 1u << 16), pe::Status::Ok);
    pe::PieceTable* table = pe::piece_alloc(&arena);
    ASSERT_EQ(pe::piece_init(table, &arena), pe::Status::Ok);
    pe::PieceRoot root0{};
    pe::PieceAddr addr{};
    ASSERT_EQ(pe::piece_push(table, root0, pe::Cell{7, 0}, &root0, &addr), pe::Status::Ok);
    pe::PieceRoot root1{};
    ASSERT_EQ(pe::piece_set(table, root0, addr, pe::Cell{9, 0}, &root1), pe::Status::Ok);
    pe::Cell old_cell{};
    pe::Cell new_cell{};
    ASSERT_EQ(pe::piece_get(table, root0, addr, &old_cell), pe::Status::Ok);
    ASSERT_EQ(pe::piece_get(table, root1, addr, &new_cell), pe::Status::Ok);
    EXPECT_EQ(old_cell.data, 7);
    EXPECT_EQ(new_cell.data, 9);
    pe::arena_destroy(&arena);
}
