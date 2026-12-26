#include "pe/api.hpp"

#include <cstring>
#include <gtest/gtest.h>

TEST(Num, SignedI8AddWraps) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let i8 a = 100;\n"
                      "  let i8 b = 50;\n"
                      "  let i8 c = a + b;\n"
                      "  halt c;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, -106);
    pe::arc_close(state);
}

TEST(Num, UnsignedU16Mul) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let u16 a = 300;\n"
                      "  let u16 b = 7;\n"
                      "  let u16 c = a * b;\n"
                      "  halt c;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 2100);
    pe::arc_close(state);
}

TEST(Num, F32Add) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let f32 a = 1.5;\n"
                      "  let f32 b = 2.25;\n"
                      "  let f32 c = a + b;\n"
                      "  let bool ok = c = 3.75;\n"
                      "  if ok then halt 1;\n"
                      "  else halt 0;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 1);
    pe::arc_close(state);
}

TEST(Num, F64Compare) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let f64 a = 1.25;\n"
                      "  let f64 b = 2.5;\n"
                      "  let bool ok = a < b;\n"
                      "  if ok then halt 1;\n"
                      "  else halt 0;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 1);
    pe::arc_close(state);
}

TEST(Num, RejectsMixedIntegerWidths) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let i8 a = 1;\n"
                      "  let i16 b = 2;\n"
                      "  let i16 c = a + b;\n"
                      "  halt c;\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(state);
}

TEST(Num, RejectsOutOfRangeI8Literal) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let i8 a = 200;\n"
                      "  halt a;\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(state);
}

TEST(Num, LiteralArithmeticTakesLocalType) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let i32 c = 1 + 2;\n"
                      "  halt c;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 3);
    EXPECT_EQ(result.kind, static_cast<pe::U8>(pe::ValKind::I32));
    pe::arc_close(state);
}

TEST(Num, IntegerLiteralInitializesFloat) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let f64 x = 2;\n"
                      "  let bool ok = x = 2.0;\n"
                      "  if ok then halt 1;\n"
                      "  else halt 0;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 1);
    pe::arc_close(state);
}

TEST(Num, RoutineReturnCoercesLiteral) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "routine i32 one() {\n"
                      "  return 1;\n"
                      "}\n"
                      "sprite main(stream frame) {\n"
                      "  let i32 v = one();\n"
                      "  halt v;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 1);
    EXPECT_EQ(result.kind, static_cast<pe::U8>(pe::ValKind::I32));
    pe::arc_close(state);
}

TEST(Num, CallLiteralTakesParameterType) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "routine i32 twice(i32 n) {\n"
                      "  let i32 v = n + n;\n"
                      "  return v;\n"
                      "}\n"
                      "sprite main(stream frame) {\n"
                      "  let i32 v = twice(4);\n"
                      "  halt v;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 8);
    pe::arc_close(state);
}

TEST(Num, AddressStoreLiteralLoadsAsTyped) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  var int main.n;\n"
                      "  store frame, 1, 9;\n"
                      "  let i32 x = load i32 frame, 1;\n"
                      "  let i32 y = x + 1;\n"
                      "  halt y;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 10);
    pe::arc_close(state);
}

TEST(Num, Unsigned64AddUsesUnsignedBits) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let u64 a = 9223372036854775807;\n"
                      "  let u64 b = a + a;\n"
                      "  let u64 c = b + 2;\n"
                      "  let bool ok = c = 0;\n"
                      "  if ok then halt 1;\n"
                      "  else halt 0;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 1);
    pe::arc_close(state);
}

TEST(Num, NarrowedFloatLiteralRefitsToF64) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let f64 y = false ? 1.5 : (f32) 2.5;\n"
                      "  let bool ok = y = 2.5;\n"
                      "  if ok then halt 1;\n"
                      "  else halt 0;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 1);
    pe::arc_close(state);
}

TEST(Num, NarrowedF16LiteralRefitsToF64) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let f64 y = false ? 1.5 : (f16) 2.5;\n"
                      "  let bool ok = y = 2.5;\n"
                      "  if ok then halt 1;\n"
                      "  else halt 0;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 1);
    pe::arc_close(state);
}

TEST(Num, ResidualPrintsUnsigned64AboveSignedMax) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, dynamic int d) {\n"
                      "  let u64 a = 9223372036854775808;\n"
                      "  if d = 0 then halt a;\n"
                      "  else halt 0;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal args[1]{};
    args[0].op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, args, 1, residual), pe::Status::Ok);
    pe::Printer* printer = pe::printer_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::print_open(printer, pe::arc_arena(state)), pe::Status::Ok);
    ASSERT_EQ(pe::print_program(state, residual, printer), pe::Status::Ok);
    EXPECT_NE(std::strstr(pe::print_buf(printer), "9223372036854775808"), nullptr);
    EXPECT_EQ(std::strstr(pe::print_buf(printer), "-9223372036854775808"), nullptr);
    pe::arc_close(state);
}

TEST(Num, PrintsUnsigned64SlotInitializer) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  var u64 main.n = 9223372036854775808;\n"
                      "  halt main.n;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Printer* printer = pe::printer_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::print_open(printer, pe::arc_arena(state)), pe::Status::Ok);
    ASSERT_EQ(pe::print_program(state, pe::arc_program(state), printer), pe::Status::Ok);
    EXPECT_NE(std::strstr(pe::print_buf(printer), "9223372036854775808"), nullptr);
    EXPECT_EQ(std::strstr(pe::print_buf(printer), "-9223372036854775808"), nullptr);
    pe::arc_close(state);
}

TEST(Num, FloatConstantPrintsFraction) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, dynamic f64 x) {\n"
                      "  let f64 y = x + 1.5;\n"
                      "  halt y;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal args[1]{};
    args[0].op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, args, 1, residual), pe::Status::Ok);
    pe::Printer* printer = pe::printer_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::print_open(printer, pe::arc_arena(state)), pe::Status::Ok);
    ASSERT_EQ(pe::print_program(state, residual, printer), pe::Status::Ok);
    EXPECT_NE(std::strstr(pe::print_buf(printer), "1.5"), nullptr);
    pe::arc_close(state);
}

TEST(Num, RejectsOutOfRangeVariableInitializer) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  var i8 main.n = 200;\n"
                      "  halt 0;\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(state);
}

TEST(Num, F16KeepsSmallMagnitude) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let f16 x = 0.000000059604644775390625;\n"
                      "  let f16 z = 0.0;\n"
                      "  let bool ok = x = z;\n"
                      "  if ok then halt 1;\n"
                      "  else halt 0;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 0);
    pe::arc_close(state);
}

TEST(Num, SignedMinDivNegOneWraps) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let int a = 1 << 63;\n"
                      "  let int b = a / -1;\n"
                      "  halt b;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, static_cast<pe::I64>(-9223372036854775807ll - 1));
    pe::arc_close(state);
}

TEST(Num, NegateSignedMinWraps) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let int a = 1 << 63;\n"
                      "  let int b = -a;\n"
                      "  halt b;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, static_cast<pe::I64>(-9223372036854775807ll - 1));
    pe::arc_close(state);
}

TEST(Num, FloatToIntOutOfRangeIsDefined) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let f64 a = 100000000000000000000.0;\n"
                      "  let int b = (int) a;\n"
                      "  halt b;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 9223372036854775807ll);
    pe::arc_close(state);
}

TEST(Num, NegativeVarInitializerAccepted) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  var int main.n = -1;\n"
                      "  halt main.n;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, -1);
    pe::arc_close(state);
}

TEST(Num, RejectsOverflowLiteralInIntArithmetic) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let int a = 1 + 9223372036854775808;\n"
                      "  halt a;\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(state);
}

TEST(Num, RejectsSignedIntLiteralAboveMax) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let int a = 9223372036854775808;\n"
                      "  halt a;\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(state);
}

TEST(Num, SignedIntMinLiteralStillAccepted) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let int a = -9223372036854775808;\n"
                      "  if a < 0 then halt 1;\n"
                      "  else halt 0;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 1);
    pe::arc_close(state);
}

TEST(Num, RejectsOverflowLiteralInComparison) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  if 9223372036854775808 < 1 then halt 1;\n"
                      "  else halt 0;\n"
                      "}\n";
    EXPECT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Parse);
    pe::arc_close(state);
}

TEST(Num, HaltAcceptsUnsignedCastAboveSignedMax) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  halt (u64)9223372036854775808;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(static_cast<pe::U64>(result.data), 9223372036854775808ull);
    pe::arc_close(state);
}

TEST(Num, Unsigned64ArithmeticKeepsOverflowLiteral) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let u64 a = 9223372036854775808 + 1;\n"
                      "  let bool ok = a = 9223372036854775809;\n"
                      "  if ok then halt 1;\n"
                      "  else halt 0;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 1);
    pe::arc_close(state);
}

TEST(Num, Unsigned64LiteralAboveSignedMax) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let u64 a = 9223372036854775808;\n"
                      "  let bool ok = a = 9223372036854775808;\n"
                      "  if ok then halt 1;\n"
                      "  else halt 0;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 1);
    pe::arc_close(state);
}

TEST(Num, SignedSubDoesNotOverflowAdd) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let int a = 1 << 62;\n"
                      "  let int b = 1 << 62;\n"
                      "  let int c = a - b;\n"
                      "  halt c;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    ASSERT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 0);
    pe::arc_close(state);
}

TEST(Num, StaticF64ReducesInResidualDivision) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  let f64 a = 1.5;\n"
                      "  let f64 b = a + 2.5;\n"
                      "  let bool ok = b = 4.0;\n"
                      "  if ok then halt 1;\n"
                      "  else halt 0;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, nullptr, 0, residual), pe::Status::Ok);
    pe::Value result{};
    ASSERT_EQ(pe::cesk_run(state, residual, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 1);
    pe::arc_close(state);
}
