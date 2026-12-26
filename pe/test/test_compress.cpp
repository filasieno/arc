#include "pe/api.hpp"

#include <cstring>
#include <gtest/gtest.h>

TEST(Compress, StaticJumpLoopResidualHaltsConstant) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  jmp start;\n"
                      "  label start;\n"
                      "  let int i = phi(entry: 3, body: k);\n"
                      "  let bool done = i = 0;\n"
                      "  br done, finish, body;\n"
                      "  label body;\n"
                      "  let int k = i - 1;\n"
                      "  jmp start;\n"
                      "  label finish;\n"
                      "  halt 1;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, nullptr, 0, residual), pe::Status::Ok);
    pe::Printer* printer = pe::printer_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::print_open(printer, pe::arc_arena(state)), pe::Status::Ok);
    ASSERT_EQ(pe::print_program(state, residual, printer), pe::Status::Ok);
    EXPECT_NE(std::strstr(pe::print_buf(printer), "halt 1"), nullptr);
    EXPECT_EQ(std::strstr(pe::print_buf(printer), "label"), nullptr);
    pe::Value result{};
    ASSERT_EQ(pe::cesk_run(state, residual, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 1);
    pe::arc_close(state);
}

TEST(Compress, StaticTailLoopResidualHaltsConstant) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  tail loop(frame, 3);\n"
                      "}\n"
                      "sprite loop(stream frame, int n) {\n"
                      "  if n = 0 then halt 1;\n"
                      "  else {\n"
                      "    let int k = n - 1;\n"
                      "    tail loop(frame, k);\n"
                      "  }\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, nullptr, 0, residual), pe::Status::Ok);
    pe::Printer* printer = pe::printer_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::print_open(printer, pe::arc_arena(state)), pe::Status::Ok);
    ASSERT_EQ(pe::print_program(state, residual, printer), pe::Status::Ok);
    EXPECT_NE(std::strstr(pe::print_buf(printer), "halt 1"), nullptr);
    EXPECT_EQ(std::strstr(pe::print_buf(printer), "tail"), nullptr);
    pe::Value result{};
    ASSERT_EQ(pe::cesk_run(state, residual, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 1);
    pe::arc_close(state);
}

TEST(Compress, DynamicJumpLoopKeepsBackEdge) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int n) {\n"
                      "  jmp start;\n"
                      "  label start;\n"
                      "  let int i = phi(entry: n, body: k);\n"
                      "  let bool done = i = 0;\n"
                      "  br done, finish, body;\n"
                      "  label body;\n"
                      "  let int k = i - 1;\n"
                      "  jmp start;\n"
                      "  label finish;\n"
                      "  halt i;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    pe::Printer* printer = pe::printer_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::print_open(printer, pe::arc_arena(state)), pe::Status::Ok);
    ASSERT_EQ(pe::print_program(state, residual, printer), pe::Status::Ok);
    EXPECT_NE(std::strstr(pe::print_buf(printer), "label"), nullptr);
    EXPECT_NE(std::strstr(pe::print_buf(printer), "jmp"), nullptr);
    pe::U32 labels = 0;
    pe::U32 jmps = 0;
    for (pe::IrStmtId i = pe::ir_stmt_first(residual); !pe::ir_stmt_none(i); i = pe::ir_next_stmt(residual, i)) {
        if (pe::ir_stmt_op(residual, i) == static_cast<pe::U8>(pe::StmtOp::Label)) ++labels;
        if (pe::ir_stmt_op(residual, i) == static_cast<pe::U8>(pe::StmtOp::Jmp)) ++jmps;
    }
    EXPECT_GE(labels, 1u);
    EXPECT_EQ(jmps, 1u);
    pe::Value args[1] = {{3, 0}};
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, pe::arc_program(state), args, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(state, residual, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, specialized.data);
    pe::arc_close(state);
}

TEST(Compress, DynamicJoinKeepsSharedLabel) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int n) {\n"
                      "  let bool c = n = 0;\n"
                      "  br c, left, right;\n"
                      "  label left;\n"
                      "  let int a = 1;\n"
                      "  jmp join;\n"
                      "  label right;\n"
                      "  let int b = 2;\n"
                      "  jmp join;\n"
                      "  label join;\n"
                      "  let int v = phi(left: a, right: b);\n"
                      "  halt v;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    pe::Printer* printer = pe::printer_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::print_open(printer, pe::arc_arena(state)), pe::Status::Ok);
    ASSERT_EQ(pe::print_program(state, residual, printer), pe::Status::Ok);
    EXPECT_NE(std::strstr(pe::print_buf(printer), "phi"), nullptr);
    pe::Value args[1] = {{0, 0}};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, residual, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(specialized.data, 1);
    args[0].data = 4;
    ASSERT_EQ(pe::cesk_run(state, residual, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(specialized.data, 2);
    pe::arc_close(state);
}
