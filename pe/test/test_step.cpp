#include "pe/api.hpp"

#include <gtest/gtest.h>

TEST(Cesk, DeepRoutineRecursionUsesContinuationTable) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "routine int down(int n) {\n"
                      "  if n = 0 then return 0;\n"
                      "  else {\n"
                      "    let int k = n - 1;\n"
                      "    let int r = down(k);\n"
                      "    let int t = r + 1;\n"
                      "    return t;\n"
                      "  }\n"
                      "}\n"
                      "sprite main(stream frame) {\n"
                      "  let int r = down(128);\n"
                      "  halt r;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    pe::U32 peak = 0;
    ASSERT_EQ(pe::cesk_run_kont_peak(state, pe::arc_program(state), nullptr, 0, &result, &peak), pe::Status::Ok);
    EXPECT_EQ(result.data, 128);
    EXPECT_GE(peak, 128u);
    pe::arc_close(state);
}

TEST(Cesk, InfiniteTailLoopReturnsLimit) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  tail main(frame);\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Value result{};
    EXPECT_EQ(pe::arc_run(state, nullptr, 0, &result), pe::Status::Limit);
    pe::arc_close(state);
}

TEST(Peval, FullyStaticTracesAgree) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "routine int add(int a, int b) {\n"
                      "  return a + b;\n"
                      "}\n"
                      "sprite main(stream frame) {\n"
                      "  let int s = add(2, 3);\n"
                      "  halt s;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::IrStmtId interp[256];
    pe::IrStmtId special[256];
    pe::U32 interp_n = 0;
    pe::U32 special_n = 0;
    pe::Value result{};
    ASSERT_EQ(pe::cesk_run_trace(state, pe::arc_program(state), nullptr, 0, &result, interp, 256, &interp_n), pe::Status::Ok);
    EXPECT_EQ(result.data, 5);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::pe_specialize_trace(state, nullptr, 0, nullptr, 0, residual, special, 256, &special_n), pe::Status::Ok);
    ASSERT_EQ(interp_n, special_n);
    for (pe::U32 i = 0; i < interp_n; ++i) EXPECT_EQ(interp[i], special[i]) << i;
    pe::arc_close(state);
}
