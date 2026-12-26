#include "pe/sym.hpp"
#include "pe/api.hpp"
#include "pe/bta.hpp"

#include <gtest/gtest.h>

static pe::Status load_src(pe::ArcState* state, const char* src) {
    return pe::arc_load(state, src, pe::cstr_len(src));
}

static bool has_op_flag(const pe::Program* program, pe::StmtOp op, pe::U32 bit) {
    for (pe::IrStmtId i = pe::ir_stmt_first(program); !pe::ir_stmt_none(i); i = pe::ir_next_stmt(program, i)) {
        if (pe::ir_stmt_op(program, i) == static_cast<pe::U8>(op) && pe::ir_stmt_has_flag(program, i, bit)) return true;
    }
    return false;
}

static bool has_op(const pe::Program* program, pe::StmtOp op) {
    for (pe::IrStmtId i = pe::ir_stmt_first(program); !pe::ir_stmt_none(i); i = pe::ir_next_stmt(program, i)) {
        if (pe::ir_stmt_op(program, i) == static_cast<pe::U8>(op)) return true;
    }
    return false;
}

TEST(BtaOp, LetStatic) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    ASSERT_EQ(load_src(state, "class stream;\nsprite main(stream frame) {\n  let int x = 1;\n  halt x;\n}\n"), pe::Status::Ok) << pe::arc_error(state)->message;
    EXPECT_TRUE(has_op_flag(pe::arc_program(state), pe::StmtOp::Let, pe::FlagStatic));
    pe::arc_close(state);
}

TEST(BtaOp, AddStatic) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    ASSERT_EQ(load_src(state, "class stream;\nsprite main(stream frame) {\n  let int x = 1 + 2;\n  halt x;\n}\n"), pe::Status::Ok) << pe::arc_error(state)->message;
    EXPECT_TRUE(has_op_flag(pe::arc_program(state), pe::StmtOp::Add, pe::FlagStatic));
    pe::arc_close(state);
}

TEST(BtaOp, SubStatic) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    ASSERT_EQ(load_src(state, "class stream;\nsprite main(stream frame) {\n  let int x = 3 - 1;\n  halt x;\n}\n"), pe::Status::Ok) << pe::arc_error(state)->message;
    EXPECT_TRUE(has_op_flag(pe::arc_program(state), pe::StmtOp::Sub, pe::FlagStatic));
    pe::arc_close(state);
}

TEST(BtaOp, MulStatic) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    ASSERT_EQ(load_src(state, "class stream;\nsprite main(stream frame) {\n  let int x = 2 * 3;\n  halt x;\n}\n"), pe::Status::Ok) << pe::arc_error(state)->message;
    EXPECT_TRUE(has_op_flag(pe::arc_program(state), pe::StmtOp::Mul, pe::FlagStatic));
    pe::arc_close(state);
}

TEST(BtaOp, DivStatic) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    ASSERT_EQ(load_src(state, "class stream;\nsprite main(stream frame) {\n  let int x = 8 / 2;\n  halt x;\n}\n"), pe::Status::Ok) << pe::arc_error(state)->message;
    EXPECT_TRUE(has_op_flag(pe::arc_program(state), pe::StmtOp::Div, pe::FlagStatic));
    pe::arc_close(state);
}

TEST(BtaOp, ModStatic) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    ASSERT_EQ(load_src(state, "class stream;\nsprite main(stream frame) {\n  let int x = 8 % 3;\n  halt x;\n}\n"), pe::Status::Ok) << pe::arc_error(state)->message;
    EXPECT_TRUE(has_op_flag(pe::arc_program(state), pe::StmtOp::Mod, pe::FlagStatic));
    pe::arc_close(state);
}

TEST(BtaOp, EqStatic) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    ASSERT_EQ(load_src(state, "class stream;\nsprite main(stream frame) {\n  let bool x = 1 = 1;\n  halt 1;\n}\n"), pe::Status::Ok) << pe::arc_error(state)->message;
    EXPECT_TRUE(has_op_flag(pe::arc_program(state), pe::StmtOp::Eq, pe::FlagStatic));
    pe::arc_close(state);
}

TEST(BtaOp, NeStatic) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    ASSERT_EQ(load_src(state, "class stream;\nsprite main(stream frame) {\n  let bool x = 1 != 2;\n  halt 1;\n}\n"), pe::Status::Ok) << pe::arc_error(state)->message;
    EXPECT_TRUE(has_op_flag(pe::arc_program(state), pe::StmtOp::Ne, pe::FlagStatic));
    pe::arc_close(state);
}

TEST(BtaOp, LtStatic) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    ASSERT_EQ(load_src(state, "class stream;\nsprite main(stream frame) {\n  let bool x = 1 < 2;\n  halt 1;\n}\n"), pe::Status::Ok) << pe::arc_error(state)->message;
    EXPECT_TRUE(has_op_flag(pe::arc_program(state), pe::StmtOp::Lt, pe::FlagStatic));
    pe::arc_close(state);
}

TEST(BtaOp, GtStatic) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    ASSERT_EQ(load_src(state, "class stream;\nsprite main(stream frame) {\n  let bool x = 2 > 1;\n  halt 1;\n}\n"), pe::Status::Ok) << pe::arc_error(state)->message;
    EXPECT_TRUE(has_op_flag(pe::arc_program(state), pe::StmtOp::Gt, pe::FlagStatic));
    pe::arc_close(state);
}

TEST(BtaOp, LeStatic) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    ASSERT_EQ(load_src(state, "class stream;\nsprite main(stream frame) {\n  let bool x = 1 <= 1;\n  halt 1;\n}\n"), pe::Status::Ok) << pe::arc_error(state)->message;
    EXPECT_TRUE(has_op_flag(pe::arc_program(state), pe::StmtOp::Le, pe::FlagStatic));
    pe::arc_close(state);
}

TEST(BtaOp, GeStatic) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    ASSERT_EQ(load_src(state, "class stream;\nsprite main(stream frame) {\n  let bool x = 2 >= 1;\n  halt 1;\n}\n"), pe::Status::Ok) << pe::arc_error(state)->message;
    EXPECT_TRUE(has_op_flag(pe::arc_program(state), pe::StmtOp::Ge, pe::FlagStatic));
    pe::arc_close(state);
}

TEST(BtaOp, ShlStatic) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    ASSERT_EQ(load_src(state, "class stream;\nsprite main(stream frame) {\n  let int x = 1 << 3;\n  halt x;\n}\n"), pe::Status::Ok) << pe::arc_error(state)->message;
    EXPECT_TRUE(has_op_flag(pe::arc_program(state), pe::StmtOp::Shl, pe::FlagStatic));
    pe::arc_close(state);
}

TEST(BtaOp, ShrStatic) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    ASSERT_EQ(load_src(state, "class stream;\nsprite main(stream frame) {\n  let int x = 8 >> 1;\n  halt x;\n}\n"), pe::Status::Ok) << pe::arc_error(state)->message;
    EXPECT_TRUE(has_op_flag(pe::arc_program(state), pe::StmtOp::Shr, pe::FlagStatic));
    pe::arc_close(state);
}

TEST(BtaOp, BitAndStatic) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    ASSERT_EQ(load_src(state, "class stream;\nsprite main(stream frame) {\n  let int x = 7 & 3;\n  halt x;\n}\n"), pe::Status::Ok) << pe::arc_error(state)->message;
    EXPECT_TRUE(has_op_flag(pe::arc_program(state), pe::StmtOp::BitAnd, pe::FlagStatic));
    pe::arc_close(state);
}

TEST(BtaOp, BitXorStatic) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    ASSERT_EQ(load_src(state, "class stream;\nsprite main(stream frame) {\n  let int x = 5 ^ 1;\n  halt x;\n}\n"), pe::Status::Ok) << pe::arc_error(state)->message;
    EXPECT_TRUE(has_op_flag(pe::arc_program(state), pe::StmtOp::BitXor, pe::FlagStatic));
    pe::arc_close(state);
}

TEST(BtaOp, BitOrStatic) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    ASSERT_EQ(load_src(state, "class stream;\nsprite main(stream frame) {\n  let int x = 4 | 1;\n  halt x;\n}\n"), pe::Status::Ok) << pe::arc_error(state)->message;
    EXPECT_TRUE(has_op_flag(pe::arc_program(state), pe::StmtOp::BitOr, pe::FlagStatic));
    pe::arc_close(state);
}

TEST(BtaOp, NegStatic) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    ASSERT_EQ(load_src(state, "class stream;\nsprite main(stream frame) {\n  let int x = -3;\n  halt x;\n}\n"), pe::Status::Ok) << pe::arc_error(state)->message;
    EXPECT_TRUE(has_op_flag(pe::arc_program(state), pe::StmtOp::Neg, pe::FlagStatic));
    pe::arc_close(state);
}

TEST(BtaOp, NotStatic) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    ASSERT_EQ(load_src(state, "class stream;\nsprite main(stream frame) {\n  let bool x = !false;\n  halt 1;\n}\n"), pe::Status::Ok) << pe::arc_error(state)->message;
    EXPECT_TRUE(has_op_flag(pe::arc_program(state), pe::StmtOp::Not, pe::FlagStatic));
    pe::arc_close(state);
}

TEST(BtaOp, BitNotStatic) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    ASSERT_EQ(load_src(state, "class stream;\nsprite main(stream frame) {\n  let int x = ~0;\n  halt x;\n}\n"), pe::Status::Ok) << pe::arc_error(state)->message;
    EXPECT_TRUE(has_op_flag(pe::arc_program(state), pe::StmtOp::BitNot, pe::FlagStatic));
    pe::arc_close(state);
}

TEST(BtaOp, PosStatic) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    ASSERT_EQ(load_src(state, "class stream;\nsprite main(stream frame) {\n  let int x = +3;\n  halt x;\n}\n"), pe::Status::Ok) << pe::arc_error(state)->message;
    EXPECT_TRUE(has_op_flag(pe::arc_program(state), pe::StmtOp::Pos, pe::FlagStatic));
    pe::arc_close(state);
}

TEST(BtaOp, CastStatic) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    ASSERT_EQ(load_src(state, "class stream;\nsprite main(stream frame, static int n) {\n  let i8 x = (i8) n;\n  halt 1;\n}\n"), pe::Status::Ok) << pe::arc_error(state)->message;
    EXPECT_TRUE(has_op_flag(pe::arc_program(state), pe::StmtOp::Cast, pe::FlagStatic));
    pe::arc_close(state);
}

TEST(BtaOp, SizeofStatic) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    ASSERT_EQ(load_src(state, "class stream;\nsprite main(stream frame, static int n) {\n  let int x = sizeof n;\n  halt x;\n}\n"), pe::Status::Ok) << pe::arc_error(state)->message;
    EXPECT_TRUE(has_op_flag(pe::arc_program(state), pe::StmtOp::Sizeof, pe::FlagStatic));
    pe::arc_close(state);
}

TEST(BtaOp, CommaStatic) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    ASSERT_EQ(load_src(state, "class stream;\nsprite main(stream frame) {\n  let int x = (1, 2);\n  halt x;\n}\n"), pe::Status::Ok) << pe::arc_error(state)->message;
    EXPECT_TRUE(has_op_flag(pe::arc_program(state), pe::StmtOp::Comma, pe::FlagStatic));
    pe::arc_close(state);
}

TEST(BtaOp, LogAndLowersToBranch) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    ASSERT_EQ(load_src(state, "class stream;\nsprite main(stream frame) {\n  let bool x = true && false;\n  halt 1;\n}\n"), pe::Status::Ok) << pe::arc_error(state)->message;
    EXPECT_TRUE(has_op_flag(pe::arc_program(state), pe::StmtOp::Br, pe::FlagStatic));
    pe::arc_close(state);
}

TEST(BtaOp, LogOrLowersToBranch) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    ASSERT_EQ(load_src(state, "class stream;\nsprite main(stream frame) {\n  let bool x = false || true;\n  halt 1;\n}\n"), pe::Status::Ok) << pe::arc_error(state)->message;
    EXPECT_TRUE(has_op_flag(pe::arc_program(state), pe::StmtOp::Br, pe::FlagStatic));
    pe::arc_close(state);
}

TEST(BtaOp, SelectLowersToBranch) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    ASSERT_EQ(load_src(state, "class stream;\nsprite main(stream frame) {\n  let int x = true ? 1 : 2;\n  halt x;\n}\n"), pe::Status::Ok) << pe::arc_error(state)->message;
    EXPECT_TRUE(has_op_flag(pe::arc_program(state), pe::StmtOp::Br, pe::FlagStatic));
    pe::arc_close(state);
}

TEST(BtaOp, HaltStatic) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    ASSERT_EQ(load_src(state, "class stream;\nsprite main(stream frame) {\n  halt 1;\n}\n"), pe::Status::Ok) << pe::arc_error(state)->message;
    EXPECT_TRUE(has_op_flag(pe::arc_program(state), pe::StmtOp::Halt, pe::FlagStatic));
    pe::arc_close(state);
}

TEST(BtaOp, HaltDynamic) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    ASSERT_EQ(load_src(state, "class stream;\nsprite main(stream frame, int x) {\n  halt x;\n}\n"), pe::Status::Ok) << pe::arc_error(state)->message;
    EXPECT_TRUE(has_op_flag(pe::arc_program(state), pe::StmtOp::Halt, pe::FlagDynamic));
    pe::arc_close(state);
}

TEST(BtaOp, CallStatic) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    ASSERT_EQ(load_src(state, "class stream;\nroutine int add(int a, int b) {\n  return a + b;\n}\nsprite main(stream frame) {\n  let int s = add(1, 2);\n  halt s;\n}\n"), pe::Status::Ok) << pe::arc_error(state)->message;
    EXPECT_TRUE(has_op_flag(pe::arc_program(state), pe::StmtOp::Call, pe::FlagStatic));
    EXPECT_TRUE(has_op_flag(pe::arc_program(state), pe::StmtOp::Return, pe::FlagStatic));
    pe::arc_close(state);
}

TEST(BtaOp, TailStatic) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    ASSERT_EQ(load_src(state, "class stream;\nsprite main(stream frame) {\n  tail next(frame);\n}\nsprite next(stream frame) {\n  halt 1;\n}\n"), pe::Status::Ok) << pe::arc_error(state)->message;
    EXPECT_TRUE(has_op_flag(pe::arc_program(state), pe::StmtOp::Tail, pe::FlagStatic));
    pe::arc_close(state);
}

TEST(BtaOp, TailFrameStatic) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    ASSERT_EQ(load_src(state, "class stream;\nsprite main(stream frame) {\n  let stream other = alloc stream;\n  tail other(other);\n}\n"), pe::Status::Ok) << pe::arc_error(state)->message;
    EXPECT_TRUE(has_op(pe::arc_program(state), pe::StmtOp::TailFrame));
    EXPECT_TRUE(has_op_flag(pe::arc_program(state), pe::StmtOp::TailFrame, pe::FlagStatic));
    pe::arc_close(state);
}

TEST(BtaOp, FrameOpcodeHasStaticTransfer) {
    pe::Arena arena{};
    ASSERT_EQ(pe::arena_create(&arena, 1u << 20), pe::Status::Ok);
    pe::Program* program = pe::program_alloc(&arena);
    pe::SymTab* syms = pe::sym_alloc(&arena);
    ASSERT_EQ(pe::sym_init(syms, &arena), pe::Status::Ok);
    ASSERT_EQ(pe::program_init(program, &arena, syms), pe::Status::Ok);
    pe::SymId cls_name = pe::sym_intern(syms, "stream", 6);
    pe::IrClassId cls = pe::program_add_class(program, cls_name);
    ASSERT_FALSE(pe::ir_class_none(cls));
    pe::SymId sprite_name = pe::sym_intern(syms, "main", 4);
    pe::IrSpriteId sprite = pe::program_add_sprite(program, sprite_name);
    ASSERT_FALSE(pe::ir_sprite_none(sprite));
    pe::ir_set_sprite_class(program, sprite, cls);
    pe::SymId frame_name = pe::sym_intern(syms, "frame", 5);
    pe::IrParamId param = pe::program_add_param(program, frame_name);
    ASSERT_FALSE(pe::ir_param_none(param));
    pe::ir_set_param_type(program, param, static_cast<pe::U8>(pe::Type::Frame));
    pe::ir_set_param_class(program, param, cls);
    pe::ir_set_sprite_param_begin(program, sprite, param);
    pe::ir_set_sprite_param_count(program, sprite, 1);
    pe::IrStmtId frame_stmt = pe::program_add_stmt(program, pe::StmtOp::Frame);
    pe::IrStmtId halt = pe::program_add_stmt(program, pe::StmtOp::Halt);
    ASSERT_FALSE(pe::ir_stmt_none(frame_stmt));
    ASSERT_FALSE(pe::ir_stmt_none(halt));
    pe::SymId local = pe::sym_intern(syms, "inst", 4);
    pe::ir_set_stmt_dst(program, frame_stmt, local);
    pe::ir_set_stmt_c_sprite(program, frame_stmt, sprite);
    pe::ir_set_stmt_type(program, frame_stmt, static_cast<pe::U8>(pe::Type::Frame));
    pe::ir_set_stmt_next(program, frame_stmt, halt);
    pe::IrAtomId one = pe::program_add_atom(program, pe::AtomOp::Int, 1);
    pe::ir_set_stmt_a_atom(program, halt, one);
    pe::ir_set_sprite_entry(program, sprite, frame_stmt);
    pe::ir_set_main_sprite(program, sprite);
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::program_layout_classes(state, program), pe::Status::Ok);
    pe::program_assign(pe::arc_program(state), program);
    ASSERT_EQ(pe::program_bta(state, nullptr), pe::Status::Ok);
    pe::program_assign(program, pe::arc_program(state));
    EXPECT_TRUE(pe::stmt_has_flag(pe::ir_stmt_flags(program, frame_stmt), pe::FlagStatic));
    pe::arc_close(state);
    pe::arena_destroy(&arena);
}

TEST(BtaOp, AllocStatic) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    ASSERT_EQ(load_src(state, "class stream;\nsprite main(stream frame) {\n  let stream other = alloc stream;\n  halt 1;\n}\n"), pe::Status::Ok) << pe::arc_error(state)->message;
    EXPECT_TRUE(has_op_flag(pe::arc_program(state), pe::StmtOp::Alloc, pe::FlagStatic));
    pe::arc_close(state);
}

TEST(BtaOp, SpriteStoreStatic) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    ASSERT_EQ(load_src(state, "class stream;\nsprite main(stream frame) {\n  var int main.n;\n  main.n = 4;\n  halt main.n;\n}\n"), pe::Status::Ok) << pe::arc_error(state)->message;
    EXPECT_TRUE(has_op(pe::arc_program(state), pe::StmtOp::Store));
    EXPECT_TRUE(has_op_flag(pe::arc_program(state), pe::StmtOp::Store, pe::FlagLive));
    pe::arc_close(state);
}

TEST(BtaOp, LoadStoreStatic) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    ASSERT_EQ(load_src(state, "class stream;\nsprite main(stream frame) {\n  store frame, 1, 4;\n  let int x = load int frame, 1;\n  halt x;\n}\n"), pe::Status::Ok) << pe::arc_error(state)->message;
    EXPECT_TRUE(has_op(pe::arc_program(state), pe::StmtOp::AddrStore));
    EXPECT_TRUE(has_op_flag(pe::arc_program(state), pe::StmtOp::Load, pe::FlagLive));
    pe::arc_close(state);
}

TEST(BtaOp, LabelJmpPhiStatic) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    ASSERT_EQ(load_src(state, "class stream;\nsprite main(stream frame) {\n  jmp start;\n  label start;\n  let int i = phi(entry: 1, start: 1);\n  halt i;\n}\n"), pe::Status::Ok) << pe::arc_error(state)->message;
    EXPECT_TRUE(has_op_flag(pe::arc_program(state), pe::StmtOp::Label, pe::FlagStatic));
    EXPECT_TRUE(has_op_flag(pe::arc_program(state), pe::StmtOp::Jmp, pe::FlagStatic));
    EXPECT_TRUE(has_op_flag(pe::arc_program(state), pe::StmtOp::Phi, pe::FlagStatic));
    pe::arc_close(state);
}

TEST(BtaOp, IfStatic) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    ASSERT_EQ(load_src(state, "class stream;\nsprite main(stream frame) {\n  if true then halt 1;\n  else halt 0;\n}\n"), pe::Status::Ok) << pe::arc_error(state)->message;
    EXPECT_TRUE(has_op_flag(pe::arc_program(state), pe::StmtOp::If, pe::FlagStatic));
    pe::arc_close(state);
}

TEST(BtaOp, LiftMarksStaticOperandOfDynamicStatement) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    ASSERT_EQ(load_src(state, "class stream;\nsprite main(stream frame, int x) {\n  let int y = x + 1;\n  halt y;\n}\n"), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    EXPECT_TRUE(has_op_flag(pe::arc_program(state), pe::StmtOp::Add, pe::FlagLift));
    pe::arc_close(state);
}

TEST(BtaOp, IncongruentStaticDemandIsRejected) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    EXPECT_EQ(load_src(state, "class stream;\nsprite main(stream frame, int x) {\n  let static int y = x;\n  halt y;\n}\n"), pe::Status::Parse);
    pe::arc_close(state);
}

TEST(BtaOp, ResidualPassesDebugTypecheck) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    ASSERT_EQ(load_src(state, "class stream;\nsprite main(stream frame, int x) {\n  halt x;\n}\n"), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    pe::arc_close(state);
}
