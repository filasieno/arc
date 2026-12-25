#include "pe/sym.hpp"
#include "pe/api.hpp"
#include "pe/bta.hpp"

#include <gtest/gtest.h>

static pe::Status load_src(pe::ArcState* session, const char* src) {
    return pe::arc_load(session, src, pe::cstr_len(src));
}

static bool has_op_flag(const pe::Program* program, pe::StmtOp op, pe::U32 bit) {
    for (pe::U32 i = 0; i < program->stmt_count; ++i) {
        if (program->stmt_op[i] == static_cast<pe::U8>(op) && pe::stmt_has_flag(program->stmt_flags[i], bit)) return true;
    }
    return false;
}

static bool has_op(const pe::Program* program, pe::StmtOp op) {
    for (pe::U32 i = 0; i < program->stmt_count; ++i) {
        if (program->stmt_op[i] == static_cast<pe::U8>(op)) return true;
    }
    return false;
}

TEST(BtaOp, LetStatic) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let int x = 1;\n  halt x;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Let, pe::FlagStatic));
    pe::arc_close(&session);
}

TEST(BtaOp, AddStatic) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let int x = 1 + 2;\n  halt x;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Add, pe::FlagStatic));
    pe::arc_close(&session);
}

TEST(BtaOp, SubStatic) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let int x = 3 - 1;\n  halt x;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Sub, pe::FlagStatic));
    pe::arc_close(&session);
}

TEST(BtaOp, MulStatic) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let int x = 2 * 3;\n  halt x;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Mul, pe::FlagStatic));
    pe::arc_close(&session);
}

TEST(BtaOp, DivStatic) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let int x = 8 / 2;\n  halt x;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Div, pe::FlagStatic));
    pe::arc_close(&session);
}

TEST(BtaOp, ModStatic) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let int x = 8 % 3;\n  halt x;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Mod, pe::FlagStatic));
    pe::arc_close(&session);
}

TEST(BtaOp, EqStatic) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let bool x = 1 = 1;\n  halt 1;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Eq, pe::FlagStatic));
    pe::arc_close(&session);
}

TEST(BtaOp, NeStatic) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let bool x = 1 != 2;\n  halt 1;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Ne, pe::FlagStatic));
    pe::arc_close(&session);
}

TEST(BtaOp, LtStatic) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let bool x = 1 < 2;\n  halt 1;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Lt, pe::FlagStatic));
    pe::arc_close(&session);
}

TEST(BtaOp, GtStatic) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let bool x = 2 > 1;\n  halt 1;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Gt, pe::FlagStatic));
    pe::arc_close(&session);
}

TEST(BtaOp, LeStatic) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let bool x = 1 <= 1;\n  halt 1;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Le, pe::FlagStatic));
    pe::arc_close(&session);
}

TEST(BtaOp, GeStatic) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let bool x = 2 >= 1;\n  halt 1;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Ge, pe::FlagStatic));
    pe::arc_close(&session);
}

TEST(BtaOp, ShlStatic) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let int x = 1 << 3;\n  halt x;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Shl, pe::FlagStatic));
    pe::arc_close(&session);
}

TEST(BtaOp, ShrStatic) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let int x = 8 >> 1;\n  halt x;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Shr, pe::FlagStatic));
    pe::arc_close(&session);
}

TEST(BtaOp, BitAndStatic) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let int x = 7 & 3;\n  halt x;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::BitAnd, pe::FlagStatic));
    pe::arc_close(&session);
}

TEST(BtaOp, BitXorStatic) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let int x = 5 ^ 1;\n  halt x;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::BitXor, pe::FlagStatic));
    pe::arc_close(&session);
}

TEST(BtaOp, BitOrStatic) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let int x = 4 | 1;\n  halt x;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::BitOr, pe::FlagStatic));
    pe::arc_close(&session);
}

TEST(BtaOp, NegStatic) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let int x = -3;\n  halt x;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Neg, pe::FlagStatic));
    pe::arc_close(&session);
}

TEST(BtaOp, NotStatic) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let bool x = !false;\n  halt 1;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Not, pe::FlagStatic));
    pe::arc_close(&session);
}

TEST(BtaOp, BitNotStatic) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let int x = ~0;\n  halt x;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::BitNot, pe::FlagStatic));
    pe::arc_close(&session);
}

TEST(BtaOp, PosStatic) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let int x = +3;\n  halt x;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Pos, pe::FlagStatic));
    pe::arc_close(&session);
}

TEST(BtaOp, CastStatic) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame, static int n) {\n  let i8 x = (i8) n;\n  halt 1;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Cast, pe::FlagStatic));
    pe::arc_close(&session);
}

TEST(BtaOp, SizeofStatic) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame, static int n) {\n  let int x = sizeof n;\n  halt x;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Sizeof, pe::FlagStatic));
    pe::arc_close(&session);
}

TEST(BtaOp, CommaStatic) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let int x = (1, 2);\n  halt x;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Comma, pe::FlagStatic));
    pe::arc_close(&session);
}

TEST(BtaOp, LogAndLowersToBranch) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let bool x = true && false;\n  halt 1;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Br, pe::FlagStatic));
    pe::arc_close(&session);
}

TEST(BtaOp, LogOrLowersToBranch) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let bool x = false || true;\n  halt 1;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Br, pe::FlagStatic));
    pe::arc_close(&session);
}

TEST(BtaOp, SelectLowersToBranch) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let int x = true ? 1 : 2;\n  halt x;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Br, pe::FlagStatic));
    pe::arc_close(&session);
}

TEST(BtaOp, HaltStatic) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  halt 1;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Halt, pe::FlagStatic));
    pe::arc_close(&session);
}

TEST(BtaOp, HaltDynamic) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame, int x) {\n  halt x;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Halt, pe::FlagDynamic));
    pe::arc_close(&session);
}

TEST(BtaOp, CallStatic) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nroutine int add(int a, int b) {\n  return a + b;\n}\nsprite main(stream frame) {\n  let int s = add(1, 2);\n  halt s;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Call, pe::FlagStatic));
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Return, pe::FlagStatic));
    pe::arc_close(&session);
}

TEST(BtaOp, TailStatic) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  tail next(frame);\n}\nsprite next(stream frame) {\n  halt 1;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Tail, pe::FlagStatic));
    pe::arc_close(&session);
}

TEST(BtaOp, TailFrameStatic) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let stream other = alloc stream;\n  tail other(other);\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op(&session.program, pe::StmtOp::TailFrame));
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::TailFrame, pe::FlagStatic));
    pe::arc_close(&session);
}

TEST(BtaOp, FrameOpcodeHasStaticTransfer) {
    pe::Program program{};
    pe::Arena arena{};
    ASSERT_EQ(pe::arena_create(&arena, 1u << 20), pe::Status::Ok);
    pe::SymTab syms{};
    ASSERT_EQ(pe::sym_init(&syms, &arena), pe::Status::Ok);
    ASSERT_EQ(pe::program_init(&program, &arena, &syms), pe::Status::Ok);
    pe::U32 cls_name = pe::sym_intern(&syms, "stream", 6).off;
    pe::U32 cls = pe::program_add_class(&program, cls_name);
    ASSERT_NE(cls, pe::kNone);
    pe::U32 sprite_name = pe::sym_intern(&syms, "main", 4).off;
    pe::U32 sprite = pe::program_add_sprite(&program, sprite_name);
    ASSERT_NE(sprite, pe::kNone);
    program.sprite_class[sprite] = cls;
    pe::U32 frame_name = pe::sym_intern(&syms, "frame", 5).off;
    ASSERT_EQ(pe::program_add_param(&program, frame_name), pe::Status::Ok);
    program.param_type[0] = static_cast<pe::U8>(pe::Type::Frame);
    program.param_class[0] = cls;
    program.sprite_param_count[sprite] = 1;
    pe::U32 frame_stmt = pe::program_add_stmt(&program, pe::StmtOp::Frame);
    pe::U32 halt = pe::program_add_stmt(&program, pe::StmtOp::Halt);
    ASSERT_NE(frame_stmt, pe::kNone);
    ASSERT_NE(halt, pe::kNone);
    pe::U32 local = pe::sym_intern(&syms, "inst", 4).off;
    program.stmt_dst[frame_stmt] = local;
    program.stmt_c[frame_stmt] = sprite;
    program.stmt_type[frame_stmt] = static_cast<pe::U8>(pe::Type::Frame);
    program.stmt_next[frame_stmt] = halt;
    pe::U32 one = pe::program_add_atom(&program, pe::AtomOp::Int, 1);
    program.stmt_a[halt] = one;
    program.sprite_entry[sprite] = frame_stmt;
    program.main_sprite = sprite;
    ASSERT_EQ(pe::program_layout_classes(&program), pe::Status::Ok);
    ASSERT_EQ(pe::program_bta(&program, nullptr), pe::Status::Ok);
    EXPECT_TRUE(pe::stmt_has_flag(program.stmt_flags[frame_stmt], pe::FlagStatic));
    pe::arena_destroy(&arena);
}

TEST(BtaOp, AllocStatic) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let stream other = alloc stream;\n  halt 1;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Alloc, pe::FlagStatic));
    pe::arc_close(&session);
}

TEST(BtaOp, SpriteStoreStatic) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  var int main.n;\n  main.n = 4;\n  halt main.n;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op(&session.program, pe::StmtOp::Store));
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Store, pe::FlagLive));
    pe::arc_close(&session);
}

TEST(BtaOp, LoadStoreStatic) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  store frame, 1, 4;\n  let int x = load int frame, 1;\n  halt x;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op(&session.program, pe::StmtOp::AddrStore));
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Load, pe::FlagLive));
    pe::arc_close(&session);
}

TEST(BtaOp, LabelJmpPhiStatic) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  jmp start;\n  label start;\n  let int i = phi(entry: 1, start: 1);\n  halt i;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Label, pe::FlagStatic));
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Jmp, pe::FlagStatic));
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Phi, pe::FlagStatic));
    pe::arc_close(&session);
}

TEST(BtaOp, IfStatic) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  if true then halt 1;\n  else halt 0;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::If, pe::FlagStatic));
    pe::arc_close(&session);
}

TEST(BtaOp, LiftMarksStaticOperandOfDynamicStatement) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame, int x) {\n  let int y = x + 1;\n  halt y;\n}\n"), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program residual{};
    ASSERT_EQ(pe::arc_specialize(&session, nullptr, 0, &dyn, 1, &residual), pe::Status::Ok);
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Add, pe::FlagLift));
    pe::arc_close(&session);
}

TEST(BtaOp, IncongruentStaticDemandIsRejected) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    EXPECT_EQ(load_src(&session, "class stream;\nsprite main(stream frame, int x) {\n  let static int y = x;\n  halt y;\n}\n"), pe::Status::Parse);
    pe::arc_close(&session);
}

TEST(BtaOp, ResidualPassesDebugTypecheck) {
    pe::ArcState session{};
    ASSERT_EQ(pe::arc_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame, int x) {\n  halt x;\n}\n"), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program residual{};
    ASSERT_EQ(pe::arc_specialize(&session, nullptr, 0, &dyn, 1, &residual), pe::Status::Ok);
    pe::arc_close(&session);
}
