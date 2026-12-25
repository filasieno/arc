#include "pe/api.hpp"

#include <cstring>
#include <gtest/gtest.h>

TEST(Peval, StaticProgramResidualHaltsConstant) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n" "routine int add(int a, int b) {\n"
                      "  return a + b;\n"
                      "}\n"
                      "sprite main(stream frame) {\n"
                      "  let int s = add(2, 3);\n"
                      "  halt s;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, nullptr, 0, &residual), pe::Status::Ok);
    pe::Value result{};
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 5);
    pe::session_close(&session);
}

TEST(Peval, DynamicMainArgResidualMatchesInterpreter) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n" "routine int inc(int a) {\n"
                      "  return a + 1;\n"
                      "}\n"
                      "sprite main(stream frame, int x) {\n"
                      "  var int main.n;\n"
                      "  main.n = x;\n"
                      "  let int s = inc(main.n);\n"
                      "  halt s;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    dyn.atom = pe::program_add_atom(&session.program, pe::AtomOp::Local, 0);
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, &dyn, 1, &residual), pe::Status::Ok);
    pe::Value args[1] = {{8, 0}};
    pe::Value interpreted{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(&session.program, &session.arena, args, 1, &interpreted), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(interpreted.data, 9);
    EXPECT_EQ(specialized.data, interpreted.data);
    pe::session_close(&session);
}

TEST(Peval, StaticLoopUnrollsToConstant) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame) {\n"
                      "  tail loop(frame, 3);\n"
                      "}\n"
                      "sprite loop(stream frame, int n) {\n"
                      "  if n = 0 then halt 1;\n"
                      "  else {\n"
                      "    let int k = n - 1;\n"
                      "    tail loop(frame, k);\n"
                      "  }\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, nullptr, 0, &residual), pe::Status::Ok);
    pe::Value result{};
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 1);
    pe::session_close(&session);
}

TEST(Peval, DynamicLoopResidualMatchesInterpreter) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame, int n) {\n"
                      "  tail loop(frame, n);\n"
                      "}\n"
                      "sprite loop(stream frame, int n) {\n"
                      "  if n = 0 then halt 1;\n"
                      "  else {\n"
                      "    let int k = n - 1;\n"
                      "    tail loop(frame, k);\n"
                      "  }\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    dyn.atom = pe::kNone;
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, &dyn, 1, &residual), pe::Status::Ok);
    pe::Value args[1] = {{3, 0}};
    pe::Value interpreted{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(&session.program, &session.arena, args, 1, &interpreted), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(interpreted.data, 1);
    EXPECT_EQ(specialized.data, interpreted.data);
    pe::session_close(&session);
}

TEST(Peval, DynamicRoutineBranchResidualMatchesInterpreter) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n" "routine int pick(int x) {\n"
                      "  let int y = x + 1;\n"
                      "  if x = 0 then return y;\n"
                      "  else return x;\n"
                      "}\n"
                      "sprite main(stream frame, int x) {\n"
                      "  let int s = pick(x);\n"
                      "  halt s;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    dyn.atom = pe::kNone;
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, &dyn, 1, &residual), pe::Status::Ok);
    pe::Value zero[1] = {{0, 0}};
    pe::Value two[1] = {{2, 0}};
    pe::Value interpreted{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(&session.program, &session.arena, zero, 1, &interpreted), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, zero, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(interpreted.data, 1);
    EXPECT_EQ(specialized.data, interpreted.data);
    ASSERT_EQ(pe::cesk_run(&session.program, &session.arena, two, 1, &interpreted), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, two, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(interpreted.data, 2);
    EXPECT_EQ(specialized.data, interpreted.data);
    pe::session_close(&session);
}

TEST(Peval, ResidualPrintKeepsSpriteVariableOwner) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame, int n) {\n"
                      "  var int main.n;\n"
                      "  main.n = n;\n"
                      "  tail loop(frame, main.n);\n"
                      "}\n"
                      "sprite loop(stream frame, int n) {\n"
                      "  var int loop.v;\n"
                      "  loop.v = 1;\n"
                      "  if n = 0 then halt loop.v;\n"
                      "  else {\n"
                      "    let int k = n - 1;\n"
                      "    tail loop(frame, k);\n"
                      "  }\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, &dyn, 1, &residual), pe::Status::Ok);
    pe::Printer printer{};
    printer.arena = &session.arena;
    ASSERT_EQ(pe::print_program(&residual, &printer), pe::Status::Ok);
    ASSERT_NE(printer.buf, nullptr);
    EXPECT_NE(std::strstr(printer.buf, "var int main.n;"), nullptr);
    EXPECT_NE(std::strstr(printer.buf, "var int loop.v;"), nullptr);
    pe::Session reprinted{};
    ASSERT_EQ(pe::session_open(&reprinted), pe::Status::Ok);
    EXPECT_EQ(pe::session_load(&reprinted, printer.buf, printer.len), pe::Status::Ok) << reprinted.error.message;
    pe::session_close(&reprinted);
    pe::session_close(&session);
}

TEST(Peval, ResidualSpriteNamesStayUnique) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame, int n) {\n"
                      "  tail loop(frame, n);\n"
                      "}\n"
                      "sprite loop(stream frame, int n) {\n"
                      "  if n = 0 then tail loop$1(frame);\n"
                      "  else {\n"
                      "    let int k = n - 1;\n"
                      "    tail loop(frame, k);\n"
                      "  }\n"
                      "}\n"
                      "sprite loop$1(stream frame) {\n"
                      "  halt 7;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, &dyn, 1, &residual), pe::Status::Ok);
    for (pe::U32 i = 0; i < residual.sprite_count; ++i) {
        for (pe::U32 j = 0; j < i; ++j) EXPECT_NE(residual.sprite_name[i], residual.sprite_name[j]);
    }
    pe::Printer printer{};
    printer.arena = &session.arena;
    ASSERT_EQ(pe::print_program(&residual, &printer), pe::Status::Ok);
    pe::Session reprinted{};
    ASSERT_EQ(pe::session_open(&reprinted), pe::Status::Ok);
    EXPECT_EQ(pe::session_load(&reprinted, printer.buf, printer.len), pe::Status::Ok) << reprinted.error.message;
    pe::session_close(&reprinted);
    pe::session_close(&session);
}

TEST(Peval, FrameDoesNotBakeCreationSlots) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame, int x) {\n"
                      "  var int main.n;\n"
                      "  main.n = 1;\n"
                      "  main.n = x;\n"
                      "  tail worker(frame, main.n);\n"
                      "  halt main.n;\n"
                      "}\n"
                      "sprite worker(stream frame, int n) {\n"
                      "  halt n;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, &dyn, 1, &residual), pe::Status::Ok);
    pe::Value args[1] = {{8, 0}};
    pe::Value interpreted{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(&session.program, &session.arena, args, 1, &interpreted), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(interpreted.data, 8);
    EXPECT_EQ(specialized.data, interpreted.data);
    pe::session_close(&session);
}

TEST(Peval, FrameDoesNotBakeCreationArguments) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame) {\n"
                      "  tail worker(frame, 8);\n"
                      "}\n"
                      "sprite worker(stream frame, int x) {\n"
                      "  halt x;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, nullptr, 0, &residual), pe::Status::Ok);
    pe::Value interpreted{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(&session.program, &session.arena, nullptr, 0, &interpreted), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, nullptr, 0, &specialized), pe::Status::Ok);
    EXPECT_EQ(interpreted.data, 8);
    EXPECT_EQ(specialized.data, interpreted.data);
    pe::session_close(&session);
}

TEST(Peval, StaticBindSurvivesFrameEntry) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame) {\n"
                      "  tail worker(frame);\n"
                      "}\n"
                      "sprite worker(stream frame) {\n"
                      "  var int worker.n;\n"
                      "  halt worker.n;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::U32 slot = pe::program_find_slot(&session.program, pe::program_find_name(&session.program, "worker", 6), pe::program_find_name(&session.program, "n", 1));
    ASSERT_NE(slot, pe::kNone);
    pe::Bind bind{};
    bind.slot = slot;
    bind.value = 5;
    bind.kind = static_cast<pe::U8>(pe::ValKind::Int);
    bind.is_static = 1;
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, &bind, 1, nullptr, 0, &residual), pe::Status::Ok);
    pe::Value interpreted{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run_slots(&session.program, &session.arena, nullptr, 0, &bind, 1, &interpreted), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, nullptr, 0, &specialized), pe::Status::Ok);
    EXPECT_EQ(interpreted.data, 5);
    EXPECT_EQ(specialized.data, interpreted.data);
    pe::session_close(&session);
}

TEST(Peval, PrintedResidualSharesSpecializedSlots) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame, int n) {\n"
                      "  tail loop(frame, n);\n"
                      "}\n"
                      "sprite loop(stream frame, int n) {\n"
                      "  var int loop.v;\n"
                      "  loop.v = n;\n"
                      "  if n = 0 then halt loop.v;\n"
                      "  else {\n"
                      "    let int k = n - 1;\n"
                      "    tail loop(frame, k);\n"
                      "  }\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, &dyn, 1, &residual), pe::Status::Ok);
    pe::Printer printer{};
    printer.arena = &session.arena;
    ASSERT_EQ(pe::print_program(&residual, &printer), pe::Status::Ok);
    ASSERT_NE(printer.buf, nullptr);
    EXPECT_NE(std::strstr(printer.buf, "var int loop.v"), nullptr);
    pe::Session reprinted{};
    ASSERT_EQ(pe::session_open(&reprinted), pe::Status::Ok);
    ASSERT_EQ(pe::session_load(&reprinted, printer.buf, printer.len), pe::Status::Ok) << reprinted.error.message;
    pe::Value args[1] = {{2, 0}};
    pe::Value interpreted{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(&session.program, &session.arena, args, 1, &interpreted), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(&reprinted.program, &reprinted.arena, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(interpreted.data, specialized.data);
    pe::session_close(&reprinted);
    pe::session_close(&session);
}

TEST(Peval, PrintedResidualKeepsFrameSlotBind) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame) {\n"
                      "  tail worker(frame);\n"
                      "}\n"
                      "sprite worker(stream frame) {\n"
                      "  var int worker.n;\n"
                      "  halt worker.n;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::U32 slot = pe::program_find_slot(&session.program, pe::program_find_name(&session.program, "worker", 6), pe::program_find_name(&session.program, "n", 1));
    ASSERT_NE(slot, pe::kNone);
    pe::Bind bind{};
    bind.slot = slot;
    bind.value = 5;
    bind.kind = static_cast<pe::U8>(pe::ValKind::Int);
    bind.is_static = 1;
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, &bind, 1, nullptr, 0, &residual), pe::Status::Ok);
    pe::Printer printer{};
    printer.arena = &session.arena;
    ASSERT_EQ(pe::print_program(&residual, &printer), pe::Status::Ok);
    pe::Session reprinted{};
    ASSERT_EQ(pe::session_open(&reprinted), pe::Status::Ok);
    ASSERT_EQ(pe::session_load(&reprinted, printer.buf, printer.len), pe::Status::Ok) << reprinted.error.message;
    pe::Value result{};
    ASSERT_EQ(pe::cesk_run(&reprinted.program, &reprinted.arena, nullptr, 0, &result), pe::Status::Ok);
    EXPECT_EQ(result.data, 5);
    pe::session_close(&reprinted);
    pe::session_close(&session);
}

TEST(Peval, PrintedResidualKeepsSlotAcrossSpecialization) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame, int n) {\n"
                      "  tail loop(frame, n);\n"
                      "}\n"
                      "sprite loop(stream frame, int n) {\n"
                      "  var int loop.v;\n"
                      "  if n = 0 then halt loop.v;\n"
                      "  else {\n"
                      "    loop.v = n;\n"
                      "    let int k = n - 1;\n"
                      "    tail loop(frame, k);\n"
                      "  }\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, &dyn, 1, &residual), pe::Status::Ok);
    pe::Printer printer{};
    printer.arena = &session.arena;
    ASSERT_EQ(pe::print_program(&residual, &printer), pe::Status::Ok);
    pe::Session reprinted{};
    ASSERT_EQ(pe::session_open(&reprinted), pe::Status::Ok);
    ASSERT_EQ(pe::session_load(&reprinted, printer.buf, printer.len), pe::Status::Ok) << reprinted.error.message;
    pe::Value args[1] = {{2, 0}};
    pe::Value interpreted{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(&session.program, &session.arena, args, 1, &interpreted), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(&reprinted.program, &reprinted.arena, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(interpreted.data, 1);
    EXPECT_EQ(specialized.data, interpreted.data);
    pe::session_close(&reprinted);
    pe::session_close(&session);
}

TEST(Peval, SpecializeKeepsVarInitializer) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame) {\n"
                      "  var int main.n = 7;\n"
                      "  halt main.n;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, nullptr, 0, &residual), pe::Status::Ok);
    pe::Value interpreted{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(&session.program, &session.arena, nullptr, 0, &interpreted), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, nullptr, 0, &specialized), pe::Status::Ok);
    EXPECT_EQ(interpreted.data, 7);
    EXPECT_EQ(specialized.data, 7);
    pe::session_close(&session);
}

TEST(Peval, FrameReentryKeepsSpriteSlot) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame) {\n"
                      "  tail producer(frame, 0);\n"
                      "}\n"
                      "sprite producer(stream frame, int step) {\n"
                      "  var int producer.n;\n"
                      "  if step = 0 then {\n"
                      "    producer.n = 5;\n"
                      "    tail consumer(frame);\n"
                      "  } else halt producer.n;\n"
                      "}\n"
                      "sprite consumer(stream frame) {\n"
                      "  tail producer(frame, 1);\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, nullptr, 0, &residual), pe::Status::Ok);
    pe::Value interpreted{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(&session.program, &session.arena, nullptr, 0, &interpreted), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, nullptr, 0, &specialized), pe::Status::Ok);
    EXPECT_EQ(interpreted.data, 5);
    EXPECT_EQ(specialized.data, interpreted.data);
    pe::session_close(&session);
}

TEST(Peval, AllocResidualMatchesInterpreter) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame) {\n"
                      "  let stream other = alloc stream;\n"
                      "  tail worker(other, 6);\n"
                      "}\n"
                      "sprite worker(stream frame, int n) {\n"
                      "  halt n;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, nullptr, 0, &residual), pe::Status::Ok);
    pe::Value interpreted{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(&session.program, &session.arena, nullptr, 0, &interpreted), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, nullptr, 0, &specialized), pe::Status::Ok);
    EXPECT_EQ(interpreted.data, 6);
    EXPECT_EQ(specialized.data, interpreted.data);
    pe::session_close(&session);
}

TEST(Peval, FreshAllocIgnoresMainFrameBind) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame) {\n"
                      "  let stream other = alloc stream;\n"
                      "  tail worker(other);\n"
                      "}\n"
                      "sprite worker(stream frame) {\n"
                      "  var int worker.n = 2;\n"
                      "  halt worker.n;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::U32 slot = pe::program_find_slot(&session.program, pe::program_find_name(&session.program, "worker", 6), pe::program_find_name(&session.program, "n", 1));
    ASSERT_NE(slot, pe::kNone);
    pe::Bind bind{};
    bind.slot = slot;
    bind.value = 8;
    bind.kind = static_cast<pe::U8>(pe::ValKind::Int);
    bind.is_static = 1;
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, &bind, 1, nullptr, 0, &residual), pe::Status::Ok);
    pe::Value interpreted{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run_slots(&session.program, &session.arena, nullptr, 0, &bind, 1, &interpreted), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, nullptr, 0, &specialized), pe::Status::Ok);
    EXPECT_EQ(interpreted.data, 2);
    EXPECT_EQ(specialized.data, interpreted.data);
    pe::session_close(&session);
}

TEST(Peval, BranchRestoresFrameClass) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "class pipe;\n"
                      "sprite main(stream frame, int flag) {\n"
                      "  if flag = 0 then {\n"
                      "    let pipe other = alloc pipe;\n"
                      "    tail worker(other);\n"
                      "  } else halt 1;\n"
                      "}\n"
                      "sprite worker(pipe frame) {\n"
                      "  var int worker.n = 4;\n"
                      "  halt worker.n;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, &dyn, 1, &residual), pe::Status::Ok);
    pe::Value zero[1] = {{0, 0}};
    pe::Value one[1] = {{1, 0}};
    pe::Value interpreted{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(&session.program, &session.arena, zero, 1, &interpreted), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, zero, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(interpreted.data, 4);
    EXPECT_EQ(specialized.data, interpreted.data);
    ASSERT_EQ(pe::cesk_run(&session.program, &session.arena, one, 1, &interpreted), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, one, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(interpreted.data, 1);
    EXPECT_EQ(specialized.data, interpreted.data);
    pe::session_close(&session);
}

TEST(Peval, SharedCallsDoNotIgnoreBufferWrites) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "buffer data;\n"
                      "routine int get() {\n"
                      "  let int x = load int data, 0;\n"
                      "  return x;\n"
                      "}\n"
                      "sprite main(stream frame, int x) {\n"
                      "  alloc data, 1;\n"
                      "  store data, 0, 1;\n"
                      "  let int a = get();\n"
                      "  store data, 0, x;\n"
                      "  let int b = get();\n"
                      "  halt b;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    dyn.atom = pe::program_add_atom(&session.program, pe::AtomOp::Local, 0);
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, &dyn, 1, &residual), pe::Status::Ok);
    pe::Value args[1] = {{9, 0}};
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(&session.program, &session.arena, args, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, 9);
    EXPECT_EQ(specialized.data, source.data);
    pe::session_close(&session);
}

TEST(Peval, ResidualizedUnfoldDoesNotShareRolledBackCall) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n"
                      "routine int id(int x) {\n"
                      "  return x;\n"
                      "}\n"
                      "routine int wrap(int x) {\n"
                      "  let int y = id(x);\n"
                      "  return y;\n"
                      "}\n"
                      "sprite main(stream frame, int x) {\n"
                      "  let int a = wrap(x);\n"
                      "  let int b = id(x);\n"
                      "  halt b;\n"
                      "}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok) << session.error.message;
    pe::AbsVal dyn{};
    dyn.op = static_cast<pe::U8>(pe::AbsOp::Dynamic);
    dyn.atom = pe::program_add_atom(&session.program, pe::AtomOp::Local, 0);
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, &dyn, 1, &residual), pe::Status::Ok);
    pe::Value args[1] = {{3, 0}};
    pe::Value source{};
    pe::Value specialized{};
    ASSERT_EQ(pe::cesk_run(&session.program, &session.arena, args, 1, &source), pe::Status::Ok);
    ASSERT_EQ(pe::cesk_run(&residual, &session.arena, args, 1, &specialized), pe::Status::Ok);
    EXPECT_EQ(source.data, 3);
    EXPECT_EQ(specialized.data, source.data);
    pe::session_close(&session);
}

TEST(Peval, ResidualMainRemainsSprite) {
    pe::Session session{};
    ASSERT_EQ(pe::session_open(&session), pe::Status::Ok);
    const char* src = "class stream;\n" "sprite main(stream frame) {\n  halt 1;\n}\n";
    ASSERT_EQ(pe::session_load(&session, src, pe::cstr_len(src)), pe::Status::Ok);
    pe::Program residual{};
    ASSERT_EQ(pe::session_specialize(&session, nullptr, 0, nullptr, 0, &residual), pe::Status::Ok);
    EXPECT_NE(residual.main_sprite, pe::kNone);
    EXPECT_LT(residual.main_sprite, residual.sprite_count);
    pe::session_close(&session);
}
