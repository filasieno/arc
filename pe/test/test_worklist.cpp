#include "pe/api.hpp"

#include <cstring>
#include <gtest/gtest.h>

static pe::U32 count_sprites(const pe::Program* program) {
    pe::U32 n = 0;
    for (pe::IrSpriteId i = pe::ir_sprite_first(program); !pe::ir_sprite_none(i); i = pe::ir_next_sprite(program, i)) ++n;
    return n;
}

TEST(Worklist, MainSeedsPendingSpecialization) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  halt 1;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, nullptr, 0, residual), pe::Status::Ok);
    EXPECT_EQ(count_sprites(residual), 1u);
    pe::Value result{};
    ASSERT_EQ(pe::cesk_run(state, residual, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 1);
    pe::arc_close(state);
}

TEST(Worklist, MarkedTailReusesResidualUnit) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int n) {\n"
                      "  tail loop(frame, n);\n"
                      "}\n"
                      "sprite loop(stream frame, int n) {\n"
                      "  if n = 0 then halt 1;\n"
                      "  else {\n"
                      "    let int k = n - 1;\n"
                      "    tail loop(frame, k);\n"
                      "  }\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    pe::U32 loop_units = 0;
    for (pe::IrSpriteId i = pe::ir_sprite_first(residual); !pe::ir_sprite_none(i); i = pe::ir_next_sprite(residual, i)) {
        if (pe::ir_sprite_origin(residual, i) != pe::ir_main_sprite(residual)) ++loop_units;
    }
    EXPECT_EQ(loop_units, 1u);
    pe::Value args[1] = {{3, 0}};
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, pe::arc_program(state), args, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(state, residual, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, specialized.data);
    pe::arc_close(state);
}

TEST(Worklist, PolyvariantStaticArgsMakeDistinctUnits) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int n) {\n"
                      "  if n = 0 then tail worker(frame, 1);\n"
                      "  else tail worker(frame, 2);\n"
                      "}\n"
                      "sprite worker(stream frame, int k) {\n"
                      "  var int worker.v;\n"
                      "  worker.v = k;\n"
                      "  halt worker.v;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    pe::U32 workers = 0;
    for (pe::IrSpriteId i = pe::ir_sprite_first(residual); !pe::ir_sprite_none(i); i = pe::ir_next_sprite(residual, i)) {
        if (i != pe::ir_main_sprite(residual)) ++workers;
    }
    EXPECT_EQ(workers, 2u);
    pe::Value args[1] = {{0, 0}};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, residual, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(specialized.data, 1);
    args[0].data = 4;
    ASSERT_EQ(pe::cesk_run(state, residual, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(specialized.data, 2);
    pe::arc_close(state);
}

TEST(Worklist, DynamicBranchSpecializesBothSuccessors) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int n) {\n"
                      "  if n = 0 then halt 1;\n"
                      "  else halt 2;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    pe::Value args[1] = {{0, 0}};
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, pe::arc_program(state), args, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(state, residual, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, 1);
    EXPECT_EQ(specialized.data, source.data);
    args[0].data = 5;
    ASSERT_EQ(pe::cesk_run(state, pe::arc_program(state), args, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(state, residual, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, 2);
    EXPECT_EQ(specialized.data, source.data);
    pe::arc_close(state);
}

TEST(Worklist, DynamicBranchEnqueuesBothCallees) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame, int n) {\n"
                      "  if n = 0 then tail left(frame);\n"
                      "  else tail right(frame);\n"
                      "}\n"
                      "sprite left(stream frame) {\n"
                      "  var int left.v;\n"
                      "  left.v = 1;\n"
                      "  halt left.v;\n"
                      "}\n"
                      "sprite right(stream frame) {\n"
                      "  var int right.v;\n"
                      "  right.v = 2;\n"
                      "  halt right.v;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, &dyn, 1, residual), pe::Status::Ok);
    EXPECT_EQ(count_sprites(residual), 3u);
    pe::Value args[1] = {{0, 0}};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(state, residual, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(specialized.data, 1);
    args[0].data = 3;
    ASSERT_EQ(pe::cesk_run(state, residual, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(specialized.data, 2);
    pe::arc_close(state);
}

TEST(Worklist, UnreachableSpriteIsAbsentFromResidual) {
    pe::ArcState* state = pe::arc_alloc();
    ASSERT_EQ(pe::arc_open(state), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "sprite main(stream frame) {\n"
                      "  halt 3;\n"
                      "}\n"
                      "sprite unused(stream frame) {\n"
                      "  halt 9;\n"
                      "}\n";
    ASSERT_EQ(pe::arc_load(state, src, pe::cstr_len(src)), pe::Status::Ok) << pe::arc_error(state)->message;
    pe::Program* residual = pe::program_alloc(pe::arc_arena(state));
    ASSERT_EQ(pe::arc_specialize(state, nullptr, 0, nullptr, 0, residual), pe::Status::Ok);
    EXPECT_EQ(count_sprites(residual), 1u);
    pe::arc_close(state);
}
