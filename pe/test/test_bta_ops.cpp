#include "pe/api.hpp"
#include "pe/bta.hpp"

#include <gtest/gtest.h>

static pe::Status load_src(pe::Session* session, const char* src) {
    return pe::session_load(session, src, pe::cstr_len(src));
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
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let int x = 1;\n  halt x;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Let, pe::FlagStatic));
    pe::session_close(&session);
}

TEST(BtaOp, AddStatic) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let int x = 1 + 2;\n  halt x;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Add, pe::FlagStatic));
    pe::session_close(&session);
}

TEST(BtaOp, SubStatic) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let int x = 3 - 1;\n  halt x;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Sub, pe::FlagStatic));
    pe::session_close(&session);
}

TEST(BtaOp, MulStatic) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let int x = 2 * 3;\n  halt x;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Mul, pe::FlagStatic));
    pe::session_close(&session);
}

TEST(BtaOp, DivStatic) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let int x = 8 / 2;\n  halt x;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Div, pe::FlagStatic));
    pe::session_close(&session);
}

TEST(BtaOp, ModStatic) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let int x = 8 % 3;\n  halt x;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Mod, pe::FlagStatic));
    pe::session_close(&session);
}

TEST(BtaOp, EqStatic) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let bool x = 1 = 1;\n  halt 1;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Eq, pe::FlagStatic));
    pe::session_close(&session);
}

TEST(BtaOp, NeStatic) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let bool x = 1 != 2;\n  halt 1;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Ne, pe::FlagStatic));
    pe::session_close(&session);
}

TEST(BtaOp, LtStatic) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let bool x = 1 < 2;\n  halt 1;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Lt, pe::FlagStatic));
    pe::session_close(&session);
}

TEST(BtaOp, GtStatic) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let bool x = 2 > 1;\n  halt 1;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Gt, pe::FlagStatic));
    pe::session_close(&session);
}

TEST(BtaOp, LeStatic) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let bool x = 1 <= 1;\n  halt 1;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Le, pe::FlagStatic));
    pe::session_close(&session);
}

TEST(BtaOp, GeStatic) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let bool x = 2 >= 1;\n  halt 1;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Ge, pe::FlagStatic));
    pe::session_close(&session);
}

TEST(BtaOp, ShlStatic) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let int x = 1 << 3;\n  halt x;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Shl, pe::FlagStatic));
    pe::session_close(&session);
}

TEST(BtaOp, ShrStatic) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let int x = 8 >> 1;\n  halt x;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Shr, pe::FlagStatic));
    pe::session_close(&session);
}

TEST(BtaOp, BitAndStatic) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let int x = 7 & 3;\n  halt x;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::BitAnd, pe::FlagStatic));
    pe::session_close(&session);
}

TEST(BtaOp, BitXorStatic) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let int x = 5 ^ 1;\n  halt x;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::BitXor, pe::FlagStatic));
    pe::session_close(&session);
}

TEST(BtaOp, BitOrStatic) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let int x = 4 | 1;\n  halt x;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::BitOr, pe::FlagStatic));
    pe::session_close(&session);
}

TEST(BtaOp, NegStatic) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let int x = -3;\n  halt x;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Neg, pe::FlagStatic));
    pe::session_close(&session);
}

TEST(BtaOp, NotStatic) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let bool x = !false;\n  halt 1;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Not, pe::FlagStatic));
    pe::session_close(&session);
}

TEST(BtaOp, BitNotStatic) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let int x = ~0;\n  halt x;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::BitNot, pe::FlagStatic));
    pe::session_close(&session);
}

TEST(BtaOp, PosStatic) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let int x = +3;\n  halt x;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Pos, pe::FlagStatic));
    pe::session_close(&session);
}

TEST(BtaOp, CastStatic) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame, static int n) {\n  let i8 x = (i8) n;\n  halt 1;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Cast, pe::FlagStatic));
    pe::session_close(&session);
}

TEST(BtaOp, SizeofStatic) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame, static int n) {\n  let int x = sizeof n;\n  halt x;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Sizeof, pe::FlagStatic));
    pe::session_close(&session);
}

TEST(BtaOp, CommaStatic) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let int x = (1, 2);\n  halt x;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Comma, pe::FlagStatic));
    pe::session_close(&session);
}

TEST(BtaOp, LogAndLowersToBranch) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let bool x = true && false;\n  halt 1;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Br, pe::FlagStatic));
    pe::session_close(&session);
}

TEST(BtaOp, LogOrLowersToBranch) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let bool x = false || true;\n  halt 1;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Br, pe::FlagStatic));
    pe::session_close(&session);
}

TEST(BtaOp, SelectLowersToBranch) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let int x = true ? 1 : 2;\n  halt x;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Br, pe::FlagStatic));
    pe::session_close(&session);
}

TEST(BtaOp, HaltStatic) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  halt 1;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Halt, pe::FlagStatic));
    pe::session_close(&session);
}

TEST(BtaOp, HaltDynamic) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame, int x) {\n  halt x;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Halt, pe::FlagDynamic));
    pe::session_close(&session);
}

TEST(BtaOp, CallStatic) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nroutine int add(int a, int b) {\n  return a + b;\n}\nsprite main(stream frame) {\n  let int s = add(1, 2);\n  halt s;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Call, pe::FlagStatic));
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Return, pe::FlagStatic));
    pe::session_close(&session);
}

TEST(BtaOp, TailStatic) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  tail next(frame);\n}\nsprite next(stream frame) {\n  halt 1;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Tail, pe::FlagStatic));
    pe::session_close(&session);
}

TEST(BtaOp, TailFrameStatic) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let stream other = alloc stream;\n  tail other(other);\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op(&session.program, pe::StmtOp::TailFrame));
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::TailFrame, pe::FlagStatic));
    pe::session_close(&session);
}

TEST(BtaOp, FrameOpcodeHasStaticTransfer) {
    pe::Program program{};
    pe::Arena arena{};
    ASSERT_EQ(pe::arena_create(&arena, 1u << 20), pe::Status::Ok);
    ASSERT_EQ(pe::program_init(&program, &arena), pe::Status::Ok);
    pe::U32 cls_name = pe::program_intern(&program, "stream", 6);
    pe::U32 cls = pe::program_add_class(&program, cls_name);
    ASSERT_NE(cls, pe::kNone);
    pe::U32 sprite_name = pe::program_intern(&program, "main", 4);
    pe::U32 sprite = pe::program_add_sprite(&program, sprite_name);
    ASSERT_NE(sprite, pe::kNone);
    program.sprite_class[sprite] = cls;
    pe::U32 frame_name = pe::program_intern(&program, "frame", 5);
    ASSERT_EQ(pe::program_add_param(&program, frame_name), pe::Status::Ok);
    program.param_type[0] = static_cast<pe::U8>(pe::Type::Frame);
    program.param_class[0] = cls;
    program.sprite_param_count[sprite] = 1;
    pe::U32 frame_stmt = pe::program_add_stmt(&program, pe::StmtOp::Frame);
    pe::U32 halt = pe::program_add_stmt(&program, pe::StmtOp::Halt);
    ASSERT_NE(frame_stmt, pe::kNone);
    ASSERT_NE(halt, pe::kNone);
    pe::U32 local = pe::program_intern(&program, "inst", 4);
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
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  let stream other = alloc stream;\n  halt 1;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Alloc, pe::FlagStatic));
    pe::session_close(&session);
}

TEST(BtaOp, SpriteStoreStatic) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  var int main.n;\n  main.n = 4;\n  halt main.n;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op(&session.program, pe::StmtOp::Store));
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Store, pe::FlagLive));
    pe::session_close(&session);
}

TEST(BtaOp, LoadStoreStatic) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  store frame, 1, 4;\n  let int x = load int frame, 1;\n  halt x;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op(&session.program, pe::StmtOp::AddrStore));
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Load, pe::FlagLive));
    pe::session_close(&session);
}

TEST(BtaOp, LabelJmpPhiStatic) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  jmp start;\n  label start;\n  let int i = phi(entry: 1, start: 1);\n  halt i;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Label, pe::FlagStatic));
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Jmp, pe::FlagStatic));
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Phi, pe::FlagStatic));
    pe::session_close(&session);
}

TEST(BtaOp, IfStatic) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame) {\n  if true then halt 1;\n  else halt 0;\n}\n"), pe::Status::Ok) << session.error.message;
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::If, pe::FlagStatic));
    pe::session_close(&session);
}

TEST(BtaOp, LiftMarksStaticOperandOfDynamicStatement) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame, int x) {\n  let int y = x + 1;\n  halt y;\n}\n"), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, &dyn, 1, &residual), pe::Status::Ok);
    EXPECT_TRUE(has_op_flag(&session.program, pe::StmtOp::Add, pe::FlagLift));
    pe::session_close(&session);
}

TEST(BtaOp, IncongruentStaticDemandIsRejected) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    EXPECT_EQ(load_src(&session, "class stream;\nsprite main(stream frame, int x) {\n  let static int y = x;\n  halt y;\n}\n"), pe::Status::Parse);
    pe::session_close(&session);
}

TEST(BtaOp, ResidualPassesDebugTypecheck) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    ASSERT_EQ(load_src(&session, "class stream;\nsprite main(stream frame, int x) {\n  halt x;\n}\n"), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, &dyn, 1, &residual), pe::Status::Ok);
    pe::session_close(&session);
}
