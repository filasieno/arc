#include "pe/api.hpp"
#include "pe/avl.hpp"
#include "pe/piece.hpp"

#include <cstring>
#include <gtest/gtest.h>

TEST(Avl, InsertKeepsPreviousRoot) {
    pe::Arena arena{};
    ASSERT_EQ(pe::arena_create(&arena, 1u << 16), pe::Status::Ok);
    pe::AvlTree tree{};
    ASSERT_EQ(pe::avl_init(&tree, &arena), pe::Status::Ok);
    pe::U32 root0 = pe::kNone;
    pe::U32 root1 = pe::kNone;
    pe::U32 root2 = pe::kNone;
    ASSERT_EQ(pe::avl_insert(&tree, root0, 1, 10, &root1), pe::Status::Ok);
    ASSERT_EQ(pe::avl_insert(&tree, root1, 2, 20, &root2), pe::Status::Ok);
    EXPECT_EQ(pe::avl_find(&tree, root1, 1), 10u);
    EXPECT_EQ(pe::avl_find(&tree, root1, 2), pe::kNone);
    EXPECT_EQ(pe::avl_find(&tree, root2, 2), 20u);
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
    pe::PieceTable table{};
    ASSERT_EQ(pe::piece_init(&table, &arena), pe::Status::Ok);
    pe::U32 root = pe::kNone;
    for (pe::U32 i = 0; i < 20; ++i) {
        pe::U32 addr = 0;
        ASSERT_EQ(pe::piece_push(&table, root, pe::Cell{static_cast<pe::I64>(i + 1), 1}, &root, &addr), pe::Status::Ok);
    }
    ASSERT_GT(table.add_cap, table.add_len);
    EXPECT_EQ(table.add[table.add_len].data, 0);
    EXPECT_EQ(table.add[table.add_len].kind, 0);
    ASSERT_EQ(pe::piece_load_text(&table, "abcd", 4), pe::Status::Ok);
    ASSERT_NE(table.orig, nullptr);
    EXPECT_EQ(table.orig[table.orig_len].data, 0);
    pe::arena_destroy(&arena);
}

TEST(Print, PreviousPrintSurvivesLaterPrint) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  halt 1;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Printer printer{};
    printer.arena = &session.arena;
    ASSERT_EQ(pe::print_program(&session.program, &printer), pe::Status::Ok);
    pe::U32 first_root = printer.root;
    char first[512];
    pe::U32 first_len = 0;
    ASSERT_EQ(pe::piece_flatten_text(&printer.text, first_root, first, sizeof(first), &first_len), pe::Status::Ok);
    ASSERT_EQ(pe::print_division(&session.program, &printer), pe::Status::Ok);
    char again[512];
    pe::U32 again_len = 0;
    ASSERT_EQ(pe::piece_flatten_text(&printer.text, printer.saved_root, again, sizeof(again), &again_len), pe::Status::Ok);
    EXPECT_EQ(again_len, first_len);
    EXPECT_EQ(std::memcmp(first, again, first_len), 0);
    pe::session_close(&session);
}

TEST(Parse, SourceCopySurvivesCallerMutation) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    char src[] = "class stream;\n"
                 "sprite main(stream frame) {\n"
                 "  halt 3;\n"
                 "}\n";
    pe::U32 n = pe::cstr_len(src);
    ASSERT_EQ(pe::session_load(&session, src, n), pe::Status::Ok) << session.error.message;
    src[0] = 'X';
    char kept[128];
    pe::U32 kept_len = 0;
    ASSERT_EQ(pe::session_source(&session, session.source_root, kept, sizeof(kept), &kept_len), pe::Status::Ok);
    EXPECT_EQ(kept[0], 'c');
    pe::Value result{};
    ASSERT_EQ(pe::session_run(&session, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 3);
    pe::session_close(&session);
}

TEST(Piece, WriteKeepsPreviousVersion) {
    pe::Arena arena{};
    ASSERT_EQ(pe::arena_create(&arena, 1u << 16), pe::Status::Ok);
    pe::PieceTable table{};
    ASSERT_EQ(pe::piece_init(&table, &arena), pe::Status::Ok);
    pe::U32 root0 = pe::kNone;
    pe::U32 addr = 0;
    ASSERT_EQ(pe::piece_push(&table, root0, pe::Cell{7, 0}, &root0, &addr), pe::Status::Ok);
    pe::U32 root1 = pe::kNone;
    ASSERT_EQ(pe::piece_set(&table, root0, addr, pe::Cell{9, 0}, &root1), pe::Status::Ok);
    pe::Cell old_cell{};
    pe::Cell new_cell{};
    ASSERT_EQ(pe::piece_get(&table, root0, addr, &old_cell), pe::Status::Ok);
    ASSERT_EQ(pe::piece_get(&table, root1, addr, &new_cell), pe::Status::Ok);
    EXPECT_EQ(old_cell.data, 7);
    EXPECT_EQ(new_cell.data, 9);
    pe::arena_destroy(&arena);
}
