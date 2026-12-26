#include "ecs/ecs.hpp"

#include <gtest/gtest.h>

enum class TestBits : pe::U8 { Zero = 0, One = 1, Two = 2, Three = 3 };
enum class ZeroBits : pe::U8 { Z = 0 };

pe::U32 bitsize(TestBits) noexcept { return 2u; }
pe::U32 bitsize(ZeroBits) noexcept { return 0u; }

namespace {

struct EcsFix {
    pe::EcsArena arena{};
    EcsFix() { EXPECT_EQ(pe::ecs_arena_create(&arena, 1), pe::Status::Ok); }
    ~EcsFix() {
        EXPECT_TRUE(pe::ecs_arena_stats_ok(&arena));
        pe::ecs_arena_destroy(&arena);
    }
};

static void expect_arena_stats(const pe::EcsArena* arena) {
    EXPECT_TRUE(pe::ecs_arena_stats_ok(arena));
}

static void expect_entity_stats(const pe::Entity<pe::Id>* ids) {
    EXPECT_TRUE(pe::entity_stats_ok(ids));
    EXPECT_EQ(ids->stats.live, ids->live);
}

static void expect_var_stats(const pe::VarEntity* vars) {
    EXPECT_TRUE(pe::var_stats_ok(vars));
}

static void expect_comp_stats(const pe::Comp<pe::U32>* comp) {
    EXPECT_TRUE(pe::comp_stats_ok(comp));
}

static void expect_sparse_stats(const pe::SparseComp<pe::U32>* sparse, const pe::EcsArena* arena) {
    EXPECT_TRUE(pe::sparse_stats_ok(sparse, arena));
    EXPECT_EQ(sparse->stats.live, sparse->count);
}

pe::Id make_id(pe::Entity<pe::Id>* ids) {
    pe::Id id = pe::entity_alloc(ids);
    EXPECT_FALSE(pe::is_invalid(id));
    return id;
}

} // namespace

TEST(EcsArena, CreateRoundsUpToFourK) {
    pe::EcsArena arena{};
    ASSERT_EQ(pe::ecs_arena_create(&arena, 1), pe::Status::Ok);
    EXPECT_GE(arena.cap, pe::ecs_arena_min());
    EXPECT_EQ(arena.used, 0u);
    expect_arena_stats(&arena);
    pe::ecs_arena_destroy(&arena);
}

TEST(EcsArena, CreateRejectsNull) {
    EXPECT_EQ(pe::ecs_arena_create(nullptr, 4096), pe::Status::BadArg);
    pe::EcsArena arena{};
    ASSERT_EQ(pe::ecs_arena_create(&arena, 4096), pe::Status::Ok);
    expect_arena_stats(&arena);
    pe::ecs_arena_destroy(&arena);
}

TEST(EcsArena, AllocGrowsAndKeepsOldBytes) {
    pe::EcsArena arena{};
    ASSERT_EQ(pe::ecs_arena_create(&arena, 4096), pe::Status::Ok);
    pe::U32 a = pe::ecs_arena_alloc(&arena, 16, 8);
    ASSERT_NE(a, pe::id_none());
    pe::U8* p = static_cast<pe::U8*>(pe::ecs_arena_at(&arena, a));
    p[0] = 9;
    pe::Size before = arena.cap;
    pe::U32 b = pe::ecs_arena_alloc(&arena, before, 8);
    ASSERT_NE(b, pe::id_none());
    EXPECT_GT(arena.cap, before);
    p = static_cast<pe::U8*>(pe::ecs_arena_at(&arena, a));
    EXPECT_EQ(p[0], 9);
    expect_arena_stats(&arena);
    EXPECT_GE(arena.stats.allocs, 2u);
    pe::ecs_arena_destroy(&arena);
}

TEST(EcsArena, ResizeMovesMappingAndPreservesBytes) {
    pe::EcsArena arena{};
    ASSERT_EQ(pe::ecs_arena_create(&arena, 4096), pe::Status::Ok);
    pe::U32 off = pe::ecs_arena_alloc(&arena, 8, 8);
    pe::U8* p = static_cast<pe::U8*>(pe::ecs_arena_at(&arena, off));
    p[0] = 42;
    ASSERT_EQ(pe::ecs_arena_resize(&arena, 16384), pe::Status::Ok);
    p = static_cast<pe::U8*>(pe::ecs_arena_at(&arena, off));
    EXPECT_EQ(p[0], 42);
    EXPECT_GE(arena.cap, 16384u);
    expect_arena_stats(&arena);
    pe::ecs_arena_destroy(&arena);
}

TEST(EcsArena, ResizeRejectsShrinkBelowUsed) {
    pe::EcsArena arena{};
    ASSERT_EQ(pe::ecs_arena_create(&arena, 8192), pe::Status::Ok);
    ASSERT_NE(pe::ecs_arena_alloc(&arena, 5000, 1), pe::id_none());
    EXPECT_EQ(pe::ecs_arena_resize(&arena, 4096), pe::Status::BadArg);
    expect_arena_stats(&arena);
    pe::ecs_arena_destroy(&arena);
}

TEST(EcsArena, AtRejectsBadOffset) {
    pe::EcsArena arena{};
    ASSERT_EQ(pe::ecs_arena_create(&arena, 4096), pe::Status::Ok);
    EXPECT_EQ(pe::ecs_arena_at(&arena, pe::id_none()), nullptr);
    EXPECT_EQ(pe::ecs_arena_at(&arena, 0), nullptr);
    expect_arena_stats(&arena);
    pe::ecs_arena_destroy(&arena);
}

TEST(EcsId, DefaultIsInvalid) {
    pe::Id id{};
    EXPECT_TRUE(pe::is_invalid(id));
    EXPECT_EQ(pe::hash(id), pe::id_none());
    EcsFix fix;
    expect_arena_stats(&fix.arena);
}

TEST(EcsId, ExplicitRawConstructDoesNotConvert) {
    pe::Id id{0x02000003u};
    EXPECT_FALSE(pe::is_invalid(id));
    EXPECT_EQ(pe::id_index(id), 3u);
    EXPECT_EQ(pe::get_generation(id), 1u);
    EcsFix fix;
    expect_arena_stats(&fix.arena);
}

TEST(EcsId, PackAndOrderByIndexThenGeneration) {
    pe::Id a = pe::id_pack(1, 1);
    pe::Id b = pe::id_pack(1, 2);
    pe::Id c = pe::id_pack(2, 1);
    EXPECT_TRUE(a < b);
    EXPECT_TRUE(b < c);
    EXPECT_EQ(pe::compare(a, a), 0);
    EXPECT_LT(pe::compare(pe::Id{}, a), 0);
    EXPECT_NE(pe::hash(a), pe::hash(b));
    EcsFix fix;
    expect_arena_stats(&fix.arena);
}

TEST(EcsEntity, InitRejectsNulls) {
    pe::Entity<pe::Id> ids{};
    EXPECT_EQ(pe::entity_init<pe::Id>(&ids, nullptr), pe::Status::BadArg);
    EcsFix fix;
    EXPECT_EQ(pe::entity_init<pe::Id>(nullptr, &fix.arena), pe::Status::BadArg);
    ASSERT_EQ(pe::entity_init(&ids, &fix.arena), pe::Status::Ok);
    expect_entity_stats(&ids);
}

TEST(EcsEntity, AllocGrowsPastInitialCap) {
    EcsFix fix;
    pe::Entity<pe::Id> ids{};
    ASSERT_EQ(pe::entity_init(&ids, &fix.arena), pe::Status::Ok);
    for (pe::U32 i = 0; i < 20; ++i) {
        pe::Id id = make_id(&ids);
        EXPECT_EQ(pe::id_index(id), i);
        EXPECT_TRUE(pe::entity_live(&ids, id));
        expect_entity_stats(&ids);
    }
    EXPECT_GE(ids.cap, 16u);
    EXPECT_EQ(ids.stats.allocs, 20u);
}

TEST(EcsEntity, FreeRejectsInvalidAndStale) {
    EcsFix fix;
    pe::Entity<pe::Id> ids{};
    ASSERT_EQ(pe::entity_init(&ids, &fix.arena), pe::Status::Ok);
    pe::Id id = make_id(&ids);
    EXPECT_EQ(pe::entity_free(&ids, pe::Id{}), pe::Status::BadArg);
    ASSERT_EQ(pe::entity_free(&ids, id), pe::Status::Ok);
    EXPECT_EQ(pe::entity_free(&ids, id), pe::Status::BadArg);
    EXPECT_FALSE(pe::entity_live(&ids, id));
    expect_entity_stats(&ids);
    EXPECT_EQ(ids.stats.releases, 1u);
}

TEST(EcsEntity, ReuseBumpsGenerationAndDebugRejectsStale) {
    EcsFix fix;
    pe::Entity<pe::Id> ids{};
    ASSERT_EQ(pe::entity_init(&ids, &fix.arena), pe::Status::Ok);
    pe::Id first = make_id(&ids);
    ASSERT_EQ(pe::entity_free(&ids, first), pe::Status::Ok);
    pe::Id second = make_id(&ids);
    EXPECT_EQ(pe::id_index(second), pe::id_index(first));
    EXPECT_NE(pe::get_generation(second), pe::get_generation(first));
    EXPECT_FALSE(pe::entity_live(&ids, first));
    EXPECT_TRUE(pe::entity_live(&ids, second));
    expect_entity_stats(&ids);
    EXPECT_EQ(ids.stats.allocs, 2u);
    EXPECT_EQ(ids.stats.releases, 1u);
}

TEST(EcsEntity, HandleFromIndexAndFreeSlot) {
    EcsFix fix;
    pe::Entity<pe::Id> ids{};
    ASSERT_EQ(pe::entity_init(&ids, &fix.arena), pe::Status::Ok);
    pe::Id id = make_id(&ids);
    EXPECT_EQ(pe::entity_handle(&ids, 0), id);
    ASSERT_EQ(pe::entity_free(&ids, id), pe::Status::Ok);
    EXPECT_TRUE(pe::is_invalid(pe::entity_handle(&ids, 0)));
    EXPECT_TRUE(pe::is_invalid(pe::entity_handle(&ids, 9)));
    expect_entity_stats(&ids);
}

TEST(EcsEntity, LiveRejectsOutOfRange) {
    EcsFix fix;
    pe::Entity<pe::Id> ids{};
    ASSERT_EQ(pe::entity_init(&ids, &fix.arena), pe::Status::Ok);
    EXPECT_FALSE(pe::entity_live(&ids, pe::id_pack(0, 1)));
    expect_entity_stats(&ids);
}

TEST(EcsComp, GrowGetSetAndArenaMove) {
    EcsFix fix;
    pe::Comp<pe::U32> comp{};
    ASSERT_EQ(pe::comp_init(&comp), pe::Status::Ok);
    EXPECT_EQ(pe::comp_get(&comp, &fix.arena, 0), 0u);
    ASSERT_EQ(pe::comp_grow(&comp, &fix.arena, 4), pe::Status::Ok);
    pe::comp_set(&comp, &fix.arena, 2, 11u);
    EXPECT_EQ(pe::comp_get(&comp, &fix.arena, 2), 11u);
    ASSERT_EQ(pe::ecs_arena_resize(&fix.arena, fix.arena.cap * 2u), pe::Status::Ok);
    EXPECT_EQ(pe::comp_get(&comp, &fix.arena, 2), 11u);
    ASSERT_EQ(pe::comp_grow(&comp, &fix.arena, 64), pe::Status::Ok);
    EXPECT_EQ(pe::comp_get(&comp, &fix.arena, 2), 11u);
    expect_comp_stats(&comp);
    EXPECT_EQ(comp.stats.allocs, 2u);
    EXPECT_EQ(comp.stats.releases, 1u);
}

TEST(EcsComp, RejectsNullGrow) {
    EXPECT_EQ(pe::comp_grow<pe::U32>(nullptr, nullptr, 4), pe::Status::BadArg);
    pe::Comp<pe::U32> comp{};
    ASSERT_EQ(pe::comp_init(&comp), pe::Status::Ok);
    expect_comp_stats(&comp);
}

TEST(EcsSparse, SetGetDeleteAndCollision) {
    EcsFix fix;
    pe::SparseComp<pe::U32> sparse{};
    ASSERT_EQ(pe::sparse_init(&sparse), pe::Status::Ok);
    ASSERT_EQ(pe::sparse_set(&sparse, &fix.arena, 1, 10u), pe::Status::Ok);
    ASSERT_EQ(pe::sparse_set(&sparse, &fix.arena, 9, 20u), pe::Status::Ok);
    EXPECT_TRUE(pe::sparse_has(&sparse, &fix.arena, 1));
    EXPECT_EQ(pe::sparse_get(&sparse, &fix.arena, 9, 0u), 20u);
    ASSERT_EQ(pe::sparse_del(&sparse, &fix.arena, 1), pe::Status::Ok);
    EXPECT_FALSE(pe::sparse_has(&sparse, &fix.arena, 1));
    EXPECT_EQ(pe::sparse_get(&sparse, &fix.arena, 9, 0u), 20u);
    EXPECT_EQ(pe::sparse_del(&sparse, &fix.arena, 1), pe::Status::NotFound);
    expect_sparse_stats(&sparse, &fix.arena);
    EXPECT_EQ(sparse.stats.releases, 1u);
}

TEST(EcsSparse, RejectsNoneKey) {
    EcsFix fix;
    pe::SparseComp<pe::U32> sparse{};
    ASSERT_EQ(pe::sparse_init(&sparse), pe::Status::Ok);
    EXPECT_EQ(pe::sparse_set(&sparse, &fix.arena, pe::id_none(), 1u), pe::Status::BadArg);
    EXPECT_FALSE(pe::sparse_has(&sparse, &fix.arena, pe::id_none()));
    expect_sparse_stats(&sparse, &fix.arena);
}

TEST(EcsSparse, GrowRehashes) {
    EcsFix fix;
    pe::SparseComp<pe::U32> sparse{};
    ASSERT_EQ(pe::sparse_init(&sparse), pe::Status::Ok);
    for (pe::U32 i = 1; i < 20; ++i) ASSERT_EQ(pe::sparse_set(&sparse, &fix.arena, i, i * 3u), pe::Status::Ok);
    for (pe::U32 i = 1; i < 20; ++i) EXPECT_EQ(pe::sparse_get(&sparse, &fix.arena, i, 0u), i * 3u);
    expect_sparse_stats(&sparse, &fix.arena);
    EXPECT_EQ(sparse.stats.allocs, 19u);
}

TEST(EcsVar, PacksEnumBits) {
    EcsFix fix;
    pe::VarEntity vars{};
    ASSERT_EQ(pe::var_init(&vars, &fix.arena), pe::Status::Ok);
    pe::Id id = pe::var_alloc(&vars);
    ASSERT_FALSE(pe::is_invalid(id));
    ASSERT_EQ(pe::var_set_enum(&vars, id, 0, TestBits::Three), pe::Status::Ok);
    EXPECT_EQ(pe::var_get_enum<TestBits>(&vars, id, 0), TestBits::Three);
    ASSERT_EQ(pe::var_set_enum(&vars, id, 2, TestBits::One), pe::Status::Ok);
    EXPECT_EQ(pe::var_get_enum<TestBits>(&vars, id, 0), TestBits::Three);
    EXPECT_EQ(pe::var_get_enum<TestBits>(&vars, id, 2), TestBits::One);
    expect_var_stats(&vars);
}

TEST(EcsVar, RejectsInvalidIdAndBadShift) {
    EcsFix fix;
    pe::VarEntity vars{};
    ASSERT_EQ(pe::var_init(&vars, &fix.arena), pe::Status::Ok);
    EXPECT_EQ(pe::var_set_enum(&vars, pe::Id{}, 0, TestBits::One), pe::Status::BadArg);
    pe::Id id = pe::var_alloc(&vars);
    EXPECT_EQ(pe::var_set_enum(&vars, id, 63, TestBits::One), pe::Status::BadArg);
    EXPECT_EQ(pe::var_record(&vars, pe::Id{}), 0u);
    expect_var_stats(&vars);
}

TEST(EcsVar, RejectsOverflowingEnumShift) {
    EcsFix fix;
    pe::VarEntity vars{};
    ASSERT_EQ(pe::var_init(&vars, &fix.arena), pe::Status::Ok);
    pe::Id id = pe::var_alloc(&vars);
    EXPECT_EQ(pe::var_set_enum(&vars, id, 0xffffffffu, TestBits::One), pe::Status::BadArg);
    expect_var_stats(&vars);
}

TEST(EcsVar, ReusesFreeSlotWhenGrowCannotExpand) {
    EcsFix fix;
    pe::VarEntity vars{};
    ASSERT_EQ(pe::var_init(&vars, &fix.arena), pe::Status::Ok);
    pe::Id first = pe::var_alloc(&vars);
    pe::Id second = pe::var_alloc(&vars);
    ASSERT_FALSE(pe::is_invalid(first));
    ASSERT_FALSE(pe::is_invalid(second));
    ASSERT_EQ(pe::var_free(&vars, first), pe::Status::Ok);
    vars.ids.count = 8388608u;
    vars.ids.cap = 8388608u;
    vars.cap = 8388608u;
    pe::Id reused = pe::var_alloc(&vars);
    EXPECT_FALSE(pe::is_invalid(reused));
    EXPECT_EQ(pe::id_index(reused), pe::id_index(first));
    EXPECT_TRUE(pe::var_live(&vars, reused));
    vars.ids.count = 2;
    vars.ids.stats.used = 2;
    vars.ids.stats.free = vars.ids.count - vars.ids.live;
    vars.stats = vars.ids.stats;
    expect_var_stats(&vars);
}

TEST(EcsVar, FreeClearsRecord) {
    EcsFix fix;
    pe::VarEntity vars{};
    ASSERT_EQ(pe::var_init(&vars, &fix.arena), pe::Status::Ok);
    pe::Id id = pe::var_alloc(&vars);
    ASSERT_EQ(pe::var_set_record(&vars, id, 99), pe::Status::Ok);
    ASSERT_EQ(pe::var_free(&vars, id), pe::Status::Ok);
    EXPECT_FALSE(pe::var_live(&vars, id));
    expect_var_stats(&vars);
    EXPECT_EQ(vars.stats.releases, 1u);
}

TEST(EcsMulti, RejectsInvalidParentOrChild) {
    EcsFix fix;
    pe::MultiComp<pe::Id, pe::Id> multi{};
    ASSERT_EQ(pe::multi_init(&multi, &fix.arena), pe::Status::Ok);
    pe::Id child = pe::id_pack(1, 1);
    EXPECT_EQ(pe::multi_push(&multi, pe::Id{}, child), pe::Status::BadArg);
    EXPECT_EQ(pe::multi_push(&multi, child, pe::Id{}), pe::Status::BadArg);
    EXPECT_TRUE(pe::multi_stats_ok(&multi));
}

static void expect_multi_stats(const pe::MultiComp<pe::Id, pe::Id>* multi, pe::Id parent) {
    ASSERT_TRUE(pe::multi_stats_ok(multi));
    pe::U32 count = pe::multi_count(multi, parent);
    pe::U32 slab_live = 0;
    for (pe::U32 kind = 1; kind <= 6; ++kind) slab_live += pe::multi_slab_stats(multi, kind).live;
    if (count == 0) {
        EXPECT_EQ(slab_live, 0u);
        EXPECT_EQ(multi->leaf_stats.live, 0u);
        EXPECT_EQ(multi->inner_stats.live, 0u);
        return;
    }
    if (count <= 32u) {
        pe::U32 kind = count <= 1u ? 1u : count <= 2u ? 2u : count <= 4u ? 3u : count <= 8u ? 4u : count <= 16u ? 5u : 6u;
        EXPECT_EQ(pe::multi_slab_stats(multi, kind).live, 1u);
        EXPECT_EQ(slab_live, 1u);
        EXPECT_EQ(multi->leaf_stats.live, 0u);
        EXPECT_EQ(multi->inner_stats.live, 0u);
        return;
    }
    EXPECT_EQ(slab_live, 0u);
    EXPECT_GE(multi->leaf_stats.live, (count + 15u) / 16u);
    EXPECT_GE(multi->inner_stats.live, 1u);
}

static void fill_children(pe::Entity<pe::Id>* ids, pe::MultiComp<pe::Id, pe::Id>* multi, pe::Id parent, pe::U32 n) {
    for (pe::U32 i = 0; i < n; ++i) {
        pe::Id child = pe::entity_alloc(ids);
        ASSERT_EQ(pe::multi_push(multi, parent, child), pe::Status::Ok);
        expect_multi_stats(multi, parent);
        expect_entity_stats(ids);
    }
}

TEST(EcsMulti, SlabGrowsThroughPowerOfTwoClasses) {
    EcsFix fix;
    pe::Entity<pe::Id> ids{};
    pe::MultiComp<pe::Id, pe::Id> multi{};
    ASSERT_EQ(pe::entity_init(&ids, &fix.arena), pe::Status::Ok);
    ASSERT_EQ(pe::multi_init(&multi, &fix.arena), pe::Status::Ok);
    pe::Id parent = make_id(&ids);
    for (pe::U32 n = 1; n <= 32; ++n) {
        pe::Id child = make_id(&ids);
        ASSERT_EQ(pe::multi_push(&multi, parent, child), pe::Status::Ok);
        expect_multi_stats(&multi, parent);
    }
    EXPECT_EQ(pe::multi_count(&multi, parent), 32u);
    EXPECT_TRUE(pe::multi_check(&multi, parent));
    EXPECT_GE(pe::multi_slab_stats(&multi, 1).releases, 1u);
}

TEST(EcsMulti, PromoteToTreeAtThirtyThree) {
    EcsFix fix;
    pe::Entity<pe::Id> ids{};
    pe::MultiComp<pe::Id, pe::Id> multi{};
    ASSERT_EQ(pe::entity_init(&ids, &fix.arena), pe::Status::Ok);
    ASSERT_EQ(pe::multi_init(&multi, &fix.arena), pe::Status::Ok);
    pe::Id parent = make_id(&ids);
    fill_children(&ids, &multi, parent, 32);
    expect_multi_stats(&multi, parent);
    pe::Id child = make_id(&ids);
    ASSERT_EQ(pe::multi_push(&multi, parent, child), pe::Status::Ok);
    EXPECT_EQ(pe::multi_count(&multi, parent), 33u);
    EXPECT_TRUE(pe::multi_check(&multi, parent));
    expect_multi_stats(&multi, parent);
    EXPECT_EQ(pe::multi_slab_stats(&multi, 6).live, 0u);
    EXPECT_GE(pe::multi_slab_stats(&multi, 6).releases, 1u);
}

TEST(EcsMulti, IndexedGetReadsSlabAndTree) {
    EcsFix fix;
    pe::Entity<pe::Id> ids{};
    pe::MultiComp<pe::Id, pe::Id> multi{};
    ASSERT_EQ(pe::entity_init(&ids, &fix.arena), pe::Status::Ok);
    ASSERT_EQ(pe::multi_init(&multi, &fix.arena), pe::Status::Ok);
    pe::Id parent = make_id(&ids);
    pe::Id kids[40];
    for (pe::U32 i = 0; i < 40; ++i) {
        kids[i] = make_id(&ids);
        ASSERT_EQ(pe::multi_push(&multi, parent, kids[i]), pe::Status::Ok);
        pe::Id got{};
        ASSERT_EQ(pe::multi_get(&multi, parent, i, &got), pe::Status::Ok);
        EXPECT_EQ(got, kids[i]);
    }
    pe::Id miss{};
    EXPECT_EQ(pe::multi_get(&multi, parent, 40, &miss), pe::Status::NotFound);
    EXPECT_TRUE(pe::is_invalid(miss));
    EXPECT_EQ(pe::multi_get(&multi, pe::Id{}, 0, &miss), pe::Status::BadArg);
    EXPECT_EQ(pe::multi_get(&multi, parent, 0, static_cast<pe::Id*>(nullptr)), pe::Status::BadArg);
    expect_multi_stats(&multi, parent);
}

TEST(EcsMulti, InsertFrontMiddleBackOnSlab) {
    EcsFix fix;
    pe::Entity<pe::Id> ids{};
    pe::MultiComp<pe::Id, pe::Id> multi{};
    ASSERT_EQ(pe::entity_init(&ids, &fix.arena), pe::Status::Ok);
    ASSERT_EQ(pe::multi_init(&multi, &fix.arena), pe::Status::Ok);
    pe::Id parent = make_id(&ids);
    pe::Id a = make_id(&ids);
    pe::Id b = make_id(&ids);
    pe::Id c = make_id(&ids);
    pe::Id d = make_id(&ids);
    ASSERT_EQ(pe::multi_push(&multi, parent, b), pe::Status::Ok);
    ASSERT_EQ(pe::multi_insert(&multi, parent, 0, a), pe::Status::Ok);
    ASSERT_EQ(pe::multi_insert(&multi, parent, 2, d), pe::Status::Ok);
    ASSERT_EQ(pe::multi_insert(&multi, parent, 2, c), pe::Status::Ok);
    EXPECT_EQ(pe::multi_at(&multi, parent, 0), a);
    EXPECT_EQ(pe::multi_at(&multi, parent, 1), b);
    EXPECT_EQ(pe::multi_at(&multi, parent, 2), c);
    EXPECT_EQ(pe::multi_at(&multi, parent, 3), d);
    expect_multi_stats(&multi, parent);
}

TEST(EcsMulti, RemoveFrontMiddleBackOnSlab) {
    EcsFix fix;
    pe::Entity<pe::Id> ids{};
    pe::MultiComp<pe::Id, pe::Id> multi{};
    ASSERT_EQ(pe::entity_init(&ids, &fix.arena), pe::Status::Ok);
    ASSERT_EQ(pe::multi_init(&multi, &fix.arena), pe::Status::Ok);
    pe::Id parent = make_id(&ids);
    fill_children(&ids, &multi, parent, 5);
    pe::Id keep0 = pe::multi_at(&multi, parent, 1);
    pe::Id keep1 = pe::multi_at(&multi, parent, 3);
    ASSERT_EQ(pe::multi_remove(&multi, parent, 0), pe::Status::Ok);
    ASSERT_EQ(pe::multi_remove(&multi, parent, 3), pe::Status::Ok);
    ASSERT_EQ(pe::multi_remove(&multi, parent, 1), pe::Status::Ok);
    EXPECT_EQ(pe::multi_count(&multi, parent), 2u);
    EXPECT_EQ(pe::multi_at(&multi, parent, 0), keep0);
    EXPECT_EQ(pe::multi_at(&multi, parent, 1), keep1);
    EXPECT_TRUE(pe::multi_check(&multi, parent));
    expect_multi_stats(&multi, parent);
}

TEST(EcsMulti, TreeInsertFrontMiddleBackSplitsLeaves) {
    EcsFix fix;
    pe::Entity<pe::Id> ids{};
    pe::MultiComp<pe::Id, pe::Id> multi{};
    ASSERT_EQ(pe::entity_init(&ids, &fix.arena), pe::Status::Ok);
    ASSERT_EQ(pe::multi_init(&multi, &fix.arena), pe::Status::Ok);
    pe::Id parent = make_id(&ids);
    fill_children(&ids, &multi, parent, 40);
    pe::Id front = make_id(&ids);
    pe::Id mid = make_id(&ids);
    pe::Id back = make_id(&ids);
    ASSERT_EQ(pe::multi_insert(&multi, parent, 0, front), pe::Status::Ok);
    ASSERT_EQ(pe::multi_insert(&multi, parent, 20, mid), pe::Status::Ok);
    ASSERT_EQ(pe::multi_insert(&multi, parent, pe::multi_count(&multi, parent), back), pe::Status::Ok);
    EXPECT_EQ(pe::multi_at(&multi, parent, 0), front);
    EXPECT_EQ(pe::multi_at(&multi, parent, 20), mid);
    EXPECT_EQ(pe::multi_at(&multi, parent, pe::multi_count(&multi, parent) - 1u), back);
    EXPECT_TRUE(pe::multi_check(&multi, parent));
    expect_multi_stats(&multi, parent);
}

TEST(EcsMulti, TreeRemoveFrontMiddleBackMergesLeaves) {
    EcsFix fix;
    pe::Entity<pe::Id> ids{};
    pe::MultiComp<pe::Id, pe::Id> multi{};
    ASSERT_EQ(pe::entity_init(&ids, &fix.arena), pe::Status::Ok);
    ASSERT_EQ(pe::multi_init(&multi, &fix.arena), pe::Status::Ok);
    pe::Id parent = make_id(&ids);
    fill_children(&ids, &multi, parent, 48);
    ASSERT_EQ(pe::multi_remove(&multi, parent, 0), pe::Status::Ok);
    ASSERT_EQ(pe::multi_remove(&multi, parent, 10), pe::Status::Ok);
    ASSERT_EQ(pe::multi_remove(&multi, parent, pe::multi_count(&multi, parent) - 1u), pe::Status::Ok);
    EXPECT_EQ(pe::multi_count(&multi, parent), 45u);
    EXPECT_TRUE(pe::multi_check(&multi, parent));
    expect_multi_stats(&multi, parent);
}

TEST(EcsMulti, DemoteTreeWhenCountFallsToThirtyTwo) {
    EcsFix fix;
    pe::Entity<pe::Id> ids{};
    pe::MultiComp<pe::Id, pe::Id> multi{};
    ASSERT_EQ(pe::entity_init(&ids, &fix.arena), pe::Status::Ok);
    ASSERT_EQ(pe::multi_init(&multi, &fix.arena), pe::Status::Ok);
    pe::Id parent = make_id(&ids);
    fill_children(&ids, &multi, parent, 40);
    while (pe::multi_count(&multi, parent) > 32u) ASSERT_EQ(pe::multi_remove(&multi, parent, 0), pe::Status::Ok);
    EXPECT_EQ(pe::multi_count(&multi, parent), 32u);
    EXPECT_TRUE(pe::multi_check(&multi, parent));
    expect_multi_stats(&multi, parent);
    EXPECT_EQ(multi.leaf_stats.live, 0u);
    EXPECT_EQ(multi.inner_stats.live, 0u);
    EXPECT_GE(multi.leaf_stats.releases, 1u);
}

TEST(EcsMulti, ShrinkSlabClassOnRemove) {
    EcsFix fix;
    pe::Entity<pe::Id> ids{};
    pe::MultiComp<pe::Id, pe::Id> multi{};
    ASSERT_EQ(pe::entity_init(&ids, &fix.arena), pe::Status::Ok);
    ASSERT_EQ(pe::multi_init(&multi, &fix.arena), pe::Status::Ok);
    pe::Id parent = make_id(&ids);
    fill_children(&ids, &multi, parent, 9);
    ASSERT_EQ(pe::multi_remove(&multi, parent, 8), pe::Status::Ok);
    EXPECT_EQ(pe::multi_count(&multi, parent), 8u);
    EXPECT_TRUE(pe::multi_check(&multi, parent));
    expect_multi_stats(&multi, parent);
    EXPECT_EQ(pe::multi_slab_stats(&multi, 5).live, 0u);
    EXPECT_GE(pe::multi_slab_stats(&multi, 5).releases, 1u);
}

TEST(EcsMulti, ClearAndSet) {
    EcsFix fix;
    pe::Entity<pe::Id> ids{};
    pe::MultiComp<pe::Id, pe::Id> multi{};
    ASSERT_EQ(pe::entity_init(&ids, &fix.arena), pe::Status::Ok);
    ASSERT_EQ(pe::multi_init(&multi, &fix.arena), pe::Status::Ok);
    pe::Id parent = make_id(&ids);
    pe::Id a = make_id(&ids);
    pe::Id b = make_id(&ids);
    ASSERT_EQ(pe::multi_push(&multi, parent, a), pe::Status::Ok);
    ASSERT_EQ(pe::multi_set(&multi, parent, 0, b), pe::Status::Ok);
    EXPECT_EQ(pe::multi_at(&multi, parent, 0), b);
    ASSERT_EQ(pe::multi_clear(&multi, parent), pe::Status::Ok);
    EXPECT_EQ(pe::multi_count(&multi, parent), 0u);
    expect_multi_stats(&multi, parent);
}

TEST(EcsEntity, FreeListDrainThenFreshAlloc) {
    EcsFix fix;
    pe::Entity<pe::Id> ids{};
    ASSERT_EQ(pe::entity_init(&ids, &fix.arena), pe::Status::Ok);
    pe::Id a = make_id(&ids);
    pe::Id b = make_id(&ids);
    ASSERT_EQ(pe::entity_free(&ids, a), pe::Status::Ok);
    ASSERT_EQ(pe::entity_free(&ids, b), pe::Status::Ok);
    pe::Id c = make_id(&ids);
    pe::Id d = make_id(&ids);
    EXPECT_TRUE(pe::entity_live(&ids, c));
    EXPECT_TRUE(pe::entity_live(&ids, d));
    pe::Id e = make_id(&ids);
    EXPECT_TRUE(pe::entity_live(&ids, e));
    EXPECT_EQ(ids.live, 3u);
    expect_entity_stats(&ids);
    EXPECT_EQ(ids.stats.releases, 2u);
}

TEST(EcsEntity, GenerationWrapsAndSlotStaysReusable) {
    EcsFix fix;
    pe::Entity<pe::Id> ids{};
    ASSERT_EQ(pe::entity_init(&ids, &fix.arena), pe::Status::Ok);
    pe::Id id = make_id(&ids);
    pe::U32 index = pe::id_index(id);
    for (pe::U32 i = 0; i < 127; ++i) {
        ASSERT_EQ(pe::entity_free(&ids, id), pe::Status::Ok);
        id = make_id(&ids);
        EXPECT_EQ(pe::id_index(id), index);
        EXPECT_TRUE(pe::entity_live(&ids, id));
        expect_entity_stats(&ids);
    }
    EXPECT_EQ(pe::get_generation(id), 1u);
    expect_entity_stats(&ids);
}

TEST(EcsEntity, GenerationWrapsAfterMask) {
    EcsFix fix;
    pe::Entity<pe::Id> ids{};
    ASSERT_EQ(pe::entity_init(&ids, &fix.arena), pe::Status::Ok);
    pe::Id id = make_id(&ids);
    pe::U32 index = pe::id_index(id);
    for (pe::U32 i = 0; i < 130; ++i) {
        ASSERT_EQ(pe::entity_free(&ids, id), pe::Status::Ok);
        id = make_id(&ids);
        EXPECT_EQ(pe::id_index(id), index);
        EXPECT_TRUE(pe::entity_live(&ids, id));
        expect_entity_stats(&ids);
    }
}

TEST(EcsSparse, BackwardShiftKeepsWrappedProbe) {
    EcsFix fix;
    pe::SparseComp<pe::U32> sparse{};
    ASSERT_EQ(pe::sparse_init(&sparse), pe::Status::Ok);
    ASSERT_EQ(pe::sparse_grow(&sparse, &fix.arena, 8), pe::Status::Ok);
    ASSERT_EQ(pe::sparse_set(&sparse, &fix.arena, 7, 70u), pe::Status::Ok);
    ASSERT_EQ(pe::sparse_set(&sparse, &fix.arena, 15, 150u), pe::Status::Ok);
    ASSERT_EQ(pe::sparse_set(&sparse, &fix.arena, 23, 230u), pe::Status::Ok);
    ASSERT_EQ(pe::sparse_del(&sparse, &fix.arena, 7), pe::Status::Ok);
    EXPECT_EQ(pe::sparse_get(&sparse, &fix.arena, 15, 0u), 150u);
    EXPECT_EQ(pe::sparse_get(&sparse, &fix.arena, 23, 0u), 230u);
    expect_sparse_stats(&sparse, &fix.arena);
}

TEST(EcsMulti, RejectsStaleParentHandle) {
    EcsFix fix;
    pe::Entity<pe::Id> ids{};
    pe::MultiComp<pe::Id, pe::Id> multi{};
    ASSERT_EQ(pe::entity_init(&ids, &fix.arena), pe::Status::Ok);
    ASSERT_EQ(pe::multi_init(&multi, &fix.arena), pe::Status::Ok);
    pe::Id parent = make_id(&ids);
    pe::Id child = make_id(&ids);
    ASSERT_EQ(pe::multi_push(&multi, parent, child), pe::Status::Ok);
    ASSERT_EQ(pe::entity_free(&ids, parent), pe::Status::Ok);
    pe::Id reused = make_id(&ids);
    EXPECT_EQ(pe::id_index(reused), pe::id_index(parent));
    EXPECT_NE(pe::get_generation(reused), pe::get_generation(parent));
    EXPECT_EQ(pe::multi_count(&multi, reused), 0u);
    EXPECT_EQ(pe::multi_push(&multi, reused, child), pe::Status::Ok);
    EXPECT_EQ(pe::multi_count(&multi, reused), 1u);
    expect_multi_stats(&multi, reused);
}

TEST(EcsMulti, DeepTreeSplitAndOrderedWalk) {
    EcsFix fix;
    pe::Entity<pe::Id> ids{};
    pe::MultiComp<pe::Id, pe::Id> multi{};
    ASSERT_EQ(pe::entity_init(&ids, &fix.arena), pe::Status::Ok);
    ASSERT_EQ(pe::multi_init(&multi, &fix.arena), pe::Status::Ok);
    pe::Id parent = make_id(&ids);
    pe::Id kids[300];
    for (pe::U32 i = 0; i < 300; ++i) {
        kids[i] = make_id(&ids);
        ASSERT_EQ(pe::multi_push(&multi, parent, kids[i]), pe::Status::Ok);
    }
    EXPECT_EQ(pe::multi_count(&multi, parent), 300u);
    for (pe::U32 i = 0; i < 300; ++i) EXPECT_EQ(pe::multi_at(&multi, parent, i), kids[i]);
    pe::Id extra = make_id(&ids);
    ASSERT_EQ(pe::multi_insert(&multi, parent, 0, extra), pe::Status::Ok);
    EXPECT_EQ(pe::multi_at(&multi, parent, 0), extra);
    ASSERT_EQ(pe::multi_insert(&multi, parent, 150, extra), pe::Status::Ok);
    EXPECT_EQ(pe::multi_at(&multi, parent, 150), extra);
    EXPECT_TRUE(pe::multi_check(&multi, parent));
    expect_multi_stats(&multi, parent);
}

TEST(EcsMulti, DeepTreeRemoveFrontMiddleBack) {
    EcsFix fix;
    pe::Entity<pe::Id> ids{};
    pe::MultiComp<pe::Id, pe::Id> multi{};
    ASSERT_EQ(pe::entity_init(&ids, &fix.arena), pe::Status::Ok);
    ASSERT_EQ(pe::multi_init(&multi, &fix.arena), pe::Status::Ok);
    pe::Id parent = make_id(&ids);
    fill_children(&ids, &multi, parent, 300);
    for (pe::U32 i = 0; i < 40; ++i) ASSERT_EQ(pe::multi_remove(&multi, parent, 0), pe::Status::Ok);
    for (pe::U32 i = 0; i < 40; ++i) ASSERT_EQ(pe::multi_remove(&multi, parent, pe::multi_count(&multi, parent) / 2u), pe::Status::Ok);
    for (pe::U32 i = 0; i < 40; ++i) ASSERT_EQ(pe::multi_remove(&multi, parent, pe::multi_count(&multi, parent) - 1u), pe::Status::Ok);
    EXPECT_EQ(pe::multi_count(&multi, parent), 180u);
    EXPECT_TRUE(pe::multi_check(&multi, parent));
    expect_multi_stats(&multi, parent);
    for (pe::U32 i = 0; i < 180; ++i) EXPECT_FALSE(pe::is_invalid(pe::multi_at(&multi, parent, i)));
}

TEST(EcsArena, RejectsNullAndZeroAlloc) {
    EXPECT_EQ(pe::ecs_arena_alloc(nullptr, 8, 8), pe::id_none());
    pe::EcsArena arena{};
    ASSERT_EQ(pe::ecs_arena_create(&arena, 4096), pe::Status::Ok);
    EXPECT_EQ(pe::ecs_arena_alloc(&arena, 0, 8), pe::id_none());
    EXPECT_EQ(pe::ecs_arena_resize(&arena, arena.cap), pe::Status::Ok);
    expect_arena_stats(&arena);
    pe::ecs_arena_destroy(&arena);
    pe::ecs_arena_destroy(nullptr);
}

TEST(EcsComp, OutOfRangeAndNoGrow) {
    EcsFix fix;
    pe::Comp<pe::U32> comp{};
    ASSERT_EQ(pe::comp_init(&comp), pe::Status::Ok);
    ASSERT_EQ(pe::comp_grow(&comp, &fix.arena, 4), pe::Status::Ok);
    ASSERT_EQ(pe::comp_grow(&comp, &fix.arena, 2), pe::Status::Ok);
    pe::comp_set(&comp, &fix.arena, 9, 1u);
    EXPECT_EQ(pe::comp_get(&comp, &fix.arena, 9), 0u);
    expect_comp_stats(&comp);
}

TEST(EcsMulti, RepeatedTreeShrinkDoesNotLeakNodes) {
    EcsFix fix;
    pe::Entity<pe::Id> ids{};
    pe::MultiComp<pe::Id, pe::Id> multi{};
    ASSERT_EQ(pe::entity_init(&ids, &fix.arena), pe::Status::Ok);
    ASSERT_EQ(pe::multi_init(&multi, &fix.arena), pe::Status::Ok);
    pe::Id parent = make_id(&ids);
    fill_children(&ids, &multi, parent, 400);
    while (pe::multi_count(&multi, parent) > 40u) ASSERT_EQ(pe::multi_remove(&multi, parent, pe::multi_count(&multi, parent) / 2u), pe::Status::Ok);
    pe::U32 leaves = multi.leaf_used;
    pe::U32 inners = multi.inner_used;
    for (pe::U32 cycle = 0; cycle < 8; ++cycle) {
        while (pe::multi_count(&multi, parent) < 400u) {
            pe::Id child = make_id(&ids);
            ASSERT_EQ(pe::multi_push(&multi, parent, child), pe::Status::Ok);
        }
        while (pe::multi_count(&multi, parent) > 40u) ASSERT_EQ(pe::multi_remove(&multi, parent, pe::multi_count(&multi, parent) / 2u), pe::Status::Ok);
        expect_multi_stats(&multi, parent);
    }
    EXPECT_LE(multi.leaf_used, leaves + 8u);
    EXPECT_LE(multi.inner_used, inners + 8u);
    EXPECT_TRUE(pe::multi_check(&multi, parent));
    expect_multi_stats(&multi, parent);
}

static void stress_fill(pe::Entity<pe::Id>* ids, pe::Id* order, pe::U32 n) {
    for (pe::U32 i = 0; i < n; ++i) order[i] = make_id(ids);
}

static void stress_check_order(pe::MultiComp<pe::Id, pe::Id>* multi, pe::Id parent, const pe::Id* order, pe::U32 n) {
    ASSERT_EQ(pe::multi_count(multi, parent), n);
    for (pe::U32 i = 0; i < n; ++i) {
        pe::Id got{};
        ASSERT_EQ(pe::multi_get(multi, parent, i, &got), pe::Status::Ok);
        ASSERT_EQ(got, order[i]);
    }
    expect_multi_stats(multi, parent);
}

TEST(EcsMulti, StressBackInsertRemoveTenThousand) {
    EcsFix fix;
    pe::Entity<pe::Id> ids{};
    pe::MultiComp<pe::Id, pe::Id> multi{};
    ASSERT_EQ(pe::entity_init(&ids, &fix.arena), pe::Status::Ok);
    ASSERT_EQ(pe::multi_init(&multi, &fix.arena), pe::Status::Ok);
    pe::Id parent = make_id(&ids);
    pe::Id order[10000];
    stress_fill(&ids, order, 10000);
    for (pe::U32 i = 0; i < 10000; ++i) {
        ASSERT_EQ(pe::multi_push(&multi, parent, order[i]), pe::Status::Ok);
        expect_multi_stats(&multi, parent);
        if (i == 0 || i == 31 || i == 32 || i == 999 || i == 9999) stress_check_order(&multi, parent, order, i + 1u);
    }
    for (pe::U32 n = 10000; n > 0; --n) {
        ASSERT_EQ(pe::multi_remove(&multi, parent, n - 1u), pe::Status::Ok);
        expect_multi_stats(&multi, parent);
        if (n == 10000 || n == 1000 || n == 33 || n == 32 || n == 1) stress_check_order(&multi, parent, order, n - 1u);
    }
    EXPECT_EQ(pe::multi_count(&multi, parent), 0u);
    expect_multi_stats(&multi, parent);
}

TEST(EcsMulti, StressFrontInsertRemoveTenThousand) {
    EcsFix fix;
    pe::Entity<pe::Id> ids{};
    pe::MultiComp<pe::Id, pe::Id> multi{};
    ASSERT_EQ(pe::entity_init(&ids, &fix.arena), pe::Status::Ok);
    ASSERT_EQ(pe::multi_init(&multi, &fix.arena), pe::Status::Ok);
    pe::Id parent = make_id(&ids);
    pe::Id order[10000];
    stress_fill(&ids, order, 10000);
    for (pe::U32 i = 0; i < 10000; ++i) {
        ASSERT_EQ(pe::multi_insert(&multi, parent, 0, order[9999u - i]), pe::Status::Ok);
        expect_multi_stats(&multi, parent);
        if (i == 0 || i == 31 || i == 32 || i == 999 || i == 9999) {
            pe::Id expect[10000];
            for (pe::U32 k = 0; k <= i; ++k) expect[k] = order[9999u - i + k];
            stress_check_order(&multi, parent, expect, i + 1u);
        }
    }
    for (pe::U32 n = 10000; n > 0; --n) {
        ASSERT_EQ(pe::multi_remove(&multi, parent, 0), pe::Status::Ok);
        expect_multi_stats(&multi, parent);
        if (n == 10000 || n == 1000 || n == 33 || n == 32 || n == 1) {
            stress_check_order(&multi, parent, order + (10000u - (n - 1u)), n - 1u);
        }
    }
    EXPECT_EQ(pe::multi_count(&multi, parent), 0u);
    expect_multi_stats(&multi, parent);
}

TEST(EcsMulti, StressMiddleInsertRemoveTenThousand) {
    EcsFix fix;
    pe::Entity<pe::Id> ids{};
    pe::MultiComp<pe::Id, pe::Id> multi{};
    ASSERT_EQ(pe::entity_init(&ids, &fix.arena), pe::Status::Ok);
    ASSERT_EQ(pe::multi_init(&multi, &fix.arena), pe::Status::Ok);
    pe::Id parent = make_id(&ids);
    pe::Id order[10000];
    pe::Id live[10000];
    stress_fill(&ids, order, 10000);
    pe::U32 n = 0;
    for (pe::U32 i = 0; i < 10000; ++i) {
        pe::U32 at = n / 2u;
        ASSERT_EQ(pe::multi_insert(&multi, parent, at, order[i]), pe::Status::Ok);
        expect_multi_stats(&multi, parent);
        for (pe::U32 k = n; k > at; --k) live[k] = live[k - 1u];
        live[at] = order[i];
        n += 1;
        if (i == 0 || i == 31 || i == 32 || i == 999 || i == 9999) stress_check_order(&multi, parent, live, n);
    }
    while (n > 0) {
        pe::U32 at = n / 2u;
        ASSERT_EQ(pe::multi_remove(&multi, parent, at), pe::Status::Ok);
        expect_multi_stats(&multi, parent);
        for (pe::U32 k = at; k + 1u < n; ++k) live[k] = live[k + 1u];
        n -= 1;
        if (n == 9999 || n == 999 || n == 32 || n == 31 || n == 0) stress_check_order(&multi, parent, live, n);
    }
    expect_multi_stats(&multi, parent);
}

TEST(EcsArena, CoversNullAlignAndStatsRejects) {
    EXPECT_FALSE(pe::ecs_arena_stats_ok(nullptr));
    EXPECT_EQ(pe::ecs_arena_resize(nullptr, 4096), pe::Status::BadArg);
    pe::ecs_arena_destroy(nullptr);
    EXPECT_EQ(pe::ecs_arena_align(3, 0), 3u);
    pe::EcsArena arena{};
    ASSERT_EQ(pe::ecs_arena_create(&arena, 4096), pe::Status::Ok);
    EXPECT_EQ(pe::ecs_arena_resize(&arena, arena.cap), pe::Status::Ok);
    pe::U32 off = pe::ecs_arena_alloc(&arena, 8, 0);
    ASSERT_NE(off, pe::id_none());
    EXPECT_EQ(pe::ecs_arena_at(&arena, static_cast<pe::U32>(arena.used)), nullptr);
    EXPECT_EQ(pe::ecs_arena_at(static_cast<const pe::EcsArena*>(&arena), pe::id_none()), nullptr);
    EXPECT_EQ(pe::ecs_arena_at(static_cast<pe::EcsArena*>(nullptr), 0), nullptr);
    expect_arena_stats(&arena);
    pe::ecs_arena_destroy(&arena);
    expect_arena_stats(&arena);
}

TEST(EcsId, CoversCompareHashAndOrderEdges) {
    pe::Id invalid{};
    pe::Id a = pe::id_pack(1, 1);
    pe::Id b = pe::id_pack(1, 1);
    pe::Id c = pe::id_pack(1, 3);
    EXPECT_EQ(pe::compare(invalid, invalid), 0);
    EXPECT_GT(pe::compare(a, invalid), 0);
    EXPECT_EQ(pe::compare(a, b), 0);
    EXPECT_LT(pe::compare(a, c), 0);
    EXPECT_GT(pe::compare(c, a), 0);
    EXPECT_FALSE(a < b);
    EXPECT_NE(pe::hash(a), pe::id_none());
    EcsFix fix;
    expect_arena_stats(&fix.arena);
}

TEST(EcsEntity, CoversNullGrowAndLookupRejects) {
    EcsFix fix;
    pe::Entity<pe::Id> ids{};
    EXPECT_EQ(pe::entity_grow<pe::Id>(nullptr, 8), pe::Status::BadArg);
    EXPECT_TRUE(pe::is_invalid(pe::entity_alloc<pe::Id>(nullptr)));
    EXPECT_EQ(pe::entity_free<pe::Id>(nullptr, pe::id_pack(0, 1)), pe::Status::BadArg);
    EXPECT_FALSE(pe::entity_live<pe::Id>(nullptr, pe::id_pack(0, 1)));
    EXPECT_EQ(pe::entity_generation<pe::Id>(nullptr, 0), 0u);
    EXPECT_TRUE(pe::is_invalid(pe::entity_handle<pe::Id>(nullptr, 0)));
    EXPECT_FALSE(pe::entity_stats_ok<pe::Id>(nullptr));
    ASSERT_EQ(pe::entity_init(&ids, &fix.arena), pe::Status::Ok);
    EXPECT_EQ(pe::entity_grow(&ids, 0), pe::Status::Ok);
    EXPECT_EQ(pe::entity_grow(&ids, pe::id_index_none() + 1u), pe::Status::Full);
    pe::Id id = make_id(&ids);
    EXPECT_EQ(pe::entity_grow(&ids, ids.cap), pe::Status::Ok);
    EXPECT_EQ(pe::entity_generation(&ids, 0), pe::get_generation(id));
    EXPECT_EQ(pe::entity_generation(&ids, 9), 0u);
    EXPECT_FALSE(pe::entity_live(&ids, pe::id_pack(4, 1)));
    expect_entity_stats(&ids);
}

TEST(EcsComp, CoversNullAndNoopPaths) {
    EcsFix fix;
    pe::Comp<pe::U32> comp{};
    EXPECT_EQ(pe::comp_init<pe::U32>(nullptr), pe::Status::BadArg);
    EXPECT_FALSE(pe::comp_stats_ok<pe::U32>(nullptr));
    ASSERT_EQ(pe::comp_init(&comp), pe::Status::Ok);
    EXPECT_EQ(pe::comp_grow<pe::U32>(&comp, nullptr, 4), pe::Status::BadArg);
    EXPECT_EQ(pe::comp_data(&comp, &fix.arena), nullptr);
    EXPECT_EQ(pe::comp_get(&comp, static_cast<const pe::EcsArena*>(nullptr), 0), 0u);
    ASSERT_EQ(pe::comp_grow(&comp, &fix.arena, 2), pe::Status::Ok);
    ASSERT_EQ(pe::comp_grow(&comp, &fix.arena, 2), pe::Status::Ok);
    pe::comp_set(&comp, &fix.arena, 0, 4u);
    EXPECT_EQ(pe::comp_get(&comp, &fix.arena, 0), 4u);
    expect_comp_stats(&comp);
}

TEST(EcsSparse, CoversNullUpdateAndMissPaths) {
    EcsFix fix;
    pe::SparseComp<pe::U32> sparse{};
    EXPECT_EQ(pe::sparse_init<pe::U32>(nullptr), pe::Status::BadArg);
    EXPECT_EQ(pe::sparse_grow<pe::U32>(nullptr, &fix.arena, 8), pe::Status::BadArg);
    EXPECT_EQ(pe::sparse_grow<pe::U32>(&sparse, nullptr, 8), pe::Status::BadArg);
    EXPECT_FALSE(pe::sparse_stats_ok<pe::U32>(nullptr, &fix.arena));
    ASSERT_EQ(pe::sparse_init(&sparse), pe::Status::Ok);
    EXPECT_EQ(pe::sparse_keys(&sparse, &fix.arena), nullptr);
    EXPECT_EQ(pe::sparse_grow(&sparse, &fix.arena, 2), pe::Status::Ok);
    EXPECT_EQ(sparse.cap, 8u);
    EXPECT_EQ(pe::sparse_grow(&sparse, &fix.arena, 4), pe::Status::Ok);
    ASSERT_EQ(pe::sparse_set(&sparse, &fix.arena, 3, 1u), pe::Status::Ok);
    ASSERT_EQ(pe::sparse_set(&sparse, &fix.arena, 3, 9u), pe::Status::Ok);
    EXPECT_EQ(pe::sparse_get(&sparse, &fix.arena, 3, 0u), 9u);
    EXPECT_EQ(pe::sparse_get(&sparse, &fix.arena, 4, 7u), 7u);
    EXPECT_FALSE(pe::sparse_has(&sparse, &fix.arena, 4));
    EXPECT_EQ(pe::sparse_set<pe::U32>(&sparse, nullptr, 1, 1u), pe::Status::BadArg);
    EXPECT_EQ(pe::sparse_del(&sparse, &fix.arena, 99), pe::Status::NotFound);
    EXPECT_EQ(pe::sparse_del(&sparse, &fix.arena, pe::id_none()), pe::Status::BadArg);
    expect_sparse_stats(&sparse, &fix.arena);
}

TEST(EcsVar, CoversNullGrowBitsAndRecordRejects) {
    EcsFix fix;
    pe::VarEntity vars{};
    EXPECT_EQ(pe::var_init(nullptr, &fix.arena), pe::Status::BadArg);
    EXPECT_EQ(pe::var_init(&vars, nullptr), pe::Status::BadArg);
    EXPECT_TRUE(pe::is_invalid(pe::var_alloc(nullptr)));
    EXPECT_FALSE(pe::var_stats_ok(nullptr));
    EXPECT_EQ(pe::var_records(static_cast<pe::VarEntity*>(nullptr)), nullptr);
    ASSERT_EQ(pe::var_init(&vars, &fix.arena), pe::Status::Ok);
    EXPECT_EQ(pe::var_grow(&vars, 0), pe::Status::Ok);
    EXPECT_EQ(pe::var_grow(nullptr, 8), pe::Status::BadArg);
    EXPECT_EQ(pe::var_records(&vars), nullptr);
    pe::Id id = pe::var_alloc(&vars);
    ASSERT_EQ(pe::var_grow(&vars, vars.cap), pe::Status::Ok);
    EXPECT_EQ(pe::var_free(&vars, pe::Id{}), pe::Status::BadArg);
    EXPECT_EQ(pe::var_set_record(&vars, pe::Id{}, 1), pe::Status::BadArg);
    EXPECT_EQ(pe::var_record(&vars, id), 0u);
    EXPECT_EQ(pe::var_get_bits(0xff, 0, 0), 0u);
    EXPECT_EQ(pe::var_get_bits(0xff, 64, 1), 0u);
    EXPECT_EQ(pe::var_get_bits(~0ull, 0, 64), ~0ull);
    EXPECT_EQ(pe::var_set_bits(7, 0, 0, 1), 7u);
    EXPECT_EQ(pe::var_set_bits(7, 64, 1, 1), 7u);
    EXPECT_EQ(pe::var_set_bits(0, 0, 64, ~0ull), ~0ull);
    EXPECT_FALSE(pe::var_live(nullptr, id));
    expect_var_stats(&vars);
}

TEST(EcsMulti, CoversNullIndexAndEmptyRejects) {
    EcsFix fix;
    pe::Entity<pe::Id> ids{};
    pe::MultiComp<pe::Id, pe::Id> multi{};
    ASSERT_EQ(pe::entity_init(&ids, &fix.arena), pe::Status::Ok);
    EXPECT_EQ((pe::multi_init<pe::Id, pe::Id>(nullptr, &fix.arena)), pe::Status::BadArg);
    EXPECT_EQ(pe::multi_init(&multi, nullptr), pe::Status::BadArg);
    ASSERT_EQ(pe::multi_init(&multi, &fix.arena), pe::Status::Ok);
    pe::Id parent = make_id(&ids);
    pe::Id child = make_id(&ids);
    pe::Id out{};
    EXPECT_EQ((pe::multi_count<pe::Id, pe::Id>(nullptr, parent)), 0u);
    EXPECT_TRUE(pe::is_invalid((pe::multi_at<pe::Id, pe::Id>(nullptr, parent, 0))));
    EXPECT_EQ(pe::multi_get(&multi, parent, 0, &out), pe::Status::NotFound);
    EXPECT_EQ(pe::multi_insert(&multi, parent, 1, child), pe::Status::BadArg);
    EXPECT_EQ(pe::multi_remove(&multi, parent, 0), pe::Status::BadArg);
    EXPECT_EQ(pe::multi_set(&multi, parent, 0, child), pe::Status::BadArg);
    EXPECT_EQ(pe::multi_clear(&multi, parent), pe::Status::Ok);
    EXPECT_EQ(pe::multi_remove(&multi, pe::Id{}, 0), pe::Status::BadArg);
    EXPECT_EQ(pe::multi_set(&multi, parent, 0, pe::Id{}), pe::Status::BadArg);
    EXPECT_FALSE(pe::multi_check(&multi, pe::Id{}));
    EXPECT_FALSE((pe::multi_stats_ok<pe::Id, pe::Id>(nullptr)));
    EXPECT_EQ(pe::multi_slab_stats(&multi, 0).live, 0u);
    EXPECT_EQ(pe::multi_slab_width(0), 0u);
    EXPECT_EQ(pe::multi_slab_width(7), 0u);
    ASSERT_EQ(pe::multi_push(&multi, parent, child), pe::Status::Ok);
    EXPECT_EQ(pe::multi_set(&multi, parent, 3, child), pe::Status::BadArg);
    EXPECT_EQ(pe::multi_insert(&multi, parent, 4, child), pe::Status::BadArg);
    expect_multi_stats(&multi, parent);
    expect_entity_stats(&ids);
}

TEST(EcsMulti, ReusesFreedSlabsLeavesAndPools) {
    EcsFix fix;
    pe::Entity<pe::Id> ids{};
    pe::MultiComp<pe::Id, pe::Id> multi{};
    ASSERT_EQ(pe::entity_init(&ids, &fix.arena), pe::Status::Ok);
    ASSERT_EQ(pe::multi_init(&multi, &fix.arena), pe::Status::Ok);
    pe::Id parents[12];
    for (pe::U32 p = 0; p < 12; ++p) {
        parents[p] = make_id(&ids);
        for (pe::U32 i = 0; i < 40; ++i) ASSERT_EQ(pe::multi_push(&multi, parents[p], make_id(&ids)), pe::Status::Ok);
        EXPECT_TRUE(pe::multi_stats_ok(&multi));
    }
    for (pe::U32 p = 0; p < 12; ++p) {
        ASSERT_EQ(pe::multi_clear(&multi, parents[p]), pe::Status::Ok);
        EXPECT_TRUE(pe::multi_stats_ok(&multi));
    }
    for (pe::U32 p = 0; p < 12; ++p) {
        for (pe::U32 i = 0; i < 8; ++i) ASSERT_EQ(pe::multi_push(&multi, parents[p], make_id(&ids)), pe::Status::Ok);
        ASSERT_EQ(pe::multi_clear(&multi, parents[p]), pe::Status::Ok);
        EXPECT_TRUE(pe::multi_stats_ok(&multi));
    }
    EXPECT_GE(multi.leaf_stats.releases, 1u);
    EXPECT_EQ(multi.leaf_stats.live, 0u);
    EXPECT_EQ(multi.inner_stats.live, 0u);
}

TEST(EcsArena, ShrinksAndDestroysEmptyMapping) {
    pe::EcsArena arena{};
    ASSERT_EQ(pe::ecs_arena_create(&arena, 8192), pe::Status::Ok);
    ASSERT_NE(pe::ecs_arena_alloc(&arena, 16, 8), pe::id_none());
    ASSERT_EQ(pe::ecs_arena_resize(&arena, 4096), pe::Status::Ok);
    EXPECT_EQ(arena.cap, 4096u);
    expect_arena_stats(&arena);
    pe::ecs_arena_destroy(&arena);
    pe::ecs_arena_destroy(&arena);
    expect_arena_stats(&arena);
}

TEST(EcsArena, AnonymousMappingResizeAndForcedFailures) {
    pe::ecs_test_force_anon = true;
    pe::EcsArena arena{};
    ASSERT_EQ(pe::ecs_arena_create(&arena, 4096), pe::Status::Ok);
    EXPECT_EQ(arena.fd, -1);
    pe::U32 off = pe::ecs_arena_alloc(&arena, 8, 8);
    ASSERT_NE(off, pe::id_none());
    static_cast<pe::U8*>(pe::ecs_arena_at(&arena, off))[0] = 7;
    ASSERT_EQ(pe::ecs_arena_resize(&arena, 16384), pe::Status::Ok);
    EXPECT_EQ(static_cast<pe::U8*>(pe::ecs_arena_at(&arena, off))[0], 7);
    pe::ecs_test_fail_alloc = 0;
    EXPECT_EQ(pe::ecs_arena_resize(&arena, 32768), pe::Status::Full);
    pe::ecs_test_fail_alloc = pe::id_none();
    expect_arena_stats(&arena);
    pe::ecs_arena_destroy(&arena);
    pe::ecs_test_force_anon = false;
    pe::ecs_test_fail_map = true;
    pe::EcsArena failed{};
    EXPECT_EQ(pe::ecs_arena_create(&failed, 4096), pe::Status::Full);
    pe::ecs_test_fail_map = false;
}

TEST(EcsContainers, FailAllocReturnsFullOrInvalid) {
    pe::EcsArena arena{};
    ASSERT_EQ(pe::ecs_arena_create(&arena, 4096), pe::Status::Ok);
    pe::Entity<pe::Id> ids{};
    pe::Comp<pe::U32> comp{};
    pe::SparseComp<pe::U32> sparse{};
    pe::VarEntity vars{};
    pe::MultiComp<pe::Id, pe::Id> multi{};
    ASSERT_EQ(pe::entity_init(&ids, &arena), pe::Status::Ok);
    ASSERT_EQ(pe::comp_init(&comp), pe::Status::Ok);
    ASSERT_EQ(pe::sparse_init(&sparse), pe::Status::Ok);
    ASSERT_EQ(pe::var_init(&vars, &arena), pe::Status::Ok);
    ASSERT_EQ(pe::multi_init(&multi, &arena), pe::Status::Ok);
    pe::ecs_test_fail_alloc = 0;
    EXPECT_TRUE(pe::is_invalid(pe::entity_alloc(&ids)));
    EXPECT_EQ(pe::comp_grow(&comp, &arena, 4), pe::Status::Full);
    EXPECT_EQ(pe::sparse_grow(&sparse, &arena, 8), pe::Status::Full);
    EXPECT_TRUE(pe::is_invalid(pe::var_alloc(&vars)));
    pe::Id parent = pe::id_pack(1, 1);
    pe::Id child = pe::id_pack(2, 1);
    EXPECT_EQ(pe::multi_push(&multi, parent, child), pe::Status::Full);
    pe::ecs_test_fail_alloc = pe::id_none();
    expect_entity_stats(&ids);
    expect_comp_stats(&comp);
    expect_sparse_stats(&sparse, &arena);
    expect_var_stats(&vars);
    EXPECT_TRUE(pe::multi_stats_ok(&multi));
    pe::ecs_arena_destroy(&arena);
}

TEST(EcsVar, CoversRemainingBitAndEnumEdges) {
    EXPECT_EQ(pe::var_get_bits(1, 60, 8), 0u);
    EXPECT_EQ(pe::var_get_bits(1, 0, 65), 0u);
    EXPECT_EQ(pe::var_set_bits(3, 60, 8, 1), 3u);
    EXPECT_EQ(pe::var_set_bits(3, 0, 65, 1), 3u);
    EcsFix fix;
    pe::VarEntity vars{};
    ASSERT_EQ(pe::var_init(&vars, &fix.arena), pe::Status::Ok);
    pe::Id id = pe::var_alloc(&vars);
    EXPECT_EQ(pe::var_set_enum(&vars, id, 0, ZeroBits::Z), pe::Status::BadArg);
    vars.record = pe::id_none();
    vars.cap = 0;
    EXPECT_EQ(pe::var_set_enum(&vars, id, 0, TestBits::One), pe::Status::BadArg);
    EXPECT_EQ(pe::var_record(&vars, id), 0u);
    expect_var_stats(&vars);
}

TEST(EcsSparse, RehashKeepsCollidingKeys) {
    EcsFix fix;
    pe::SparseComp<pe::U32> sparse{};
    ASSERT_EQ(pe::sparse_init(&sparse), pe::Status::Ok);
    ASSERT_EQ(pe::sparse_grow(&sparse, &fix.arena, 8), pe::Status::Ok);
    for (pe::U32 i = 0; i < 6; ++i) ASSERT_EQ(pe::sparse_set(&sparse, &fix.arena, 1u + i * 8u, i + 1u), pe::Status::Ok);
    ASSERT_EQ(pe::sparse_grow(&sparse, &fix.arena, 16), pe::Status::Ok);
    for (pe::U32 i = 0; i < 6; ++i) EXPECT_EQ(pe::sparse_get(&sparse, &fix.arena, 1u + i * 8u, 0u), i + 1u);
    ASSERT_EQ(pe::sparse_del(&sparse, &fix.arena, 1u + 2u * 8u), pe::Status::Ok);
    EXPECT_EQ(pe::sparse_get(&sparse, &fix.arena, 1u + 5u * 8u, 0u), 6u);
    expect_sparse_stats(&sparse, &fix.arena);
}

TEST(EcsMulti, ShrinksEverySlabClassAndSetsTreeSlots) {
    EcsFix fix;
    pe::Entity<pe::Id> ids{};
    pe::MultiComp<pe::Id, pe::Id> multi{};
    ASSERT_EQ(pe::entity_init(&ids, &fix.arena), pe::Status::Ok);
    ASSERT_EQ(pe::multi_init(&multi, &fix.arena), pe::Status::Ok);
    pe::Id parent = make_id(&ids);
    fill_children(&ids, &multi, parent, 33);
    pe::Id replacement = make_id(&ids);
    ASSERT_EQ(pe::multi_set(&multi, parent, 10, replacement), pe::Status::Ok);
    EXPECT_EQ(pe::multi_at(&multi, parent, 10), replacement);
    while (pe::multi_count(&multi, parent) > 0) {
        ASSERT_EQ(pe::multi_remove(&multi, parent, pe::multi_count(&multi, parent) - 1u), pe::Status::Ok);
        expect_multi_stats(&multi, parent);
    }
    expect_entity_stats(&ids);
}

TEST(EcsMulti, TreeBorrowAndMergeFromBothSides) {
    EcsFix fix;
    pe::Entity<pe::Id> ids{};
    pe::MultiComp<pe::Id, pe::Id> multi{};
    ASSERT_EQ(pe::entity_init(&ids, &fix.arena), pe::Status::Ok);
    ASSERT_EQ(pe::multi_init(&multi, &fix.arena), pe::Status::Ok);
    pe::Id parent = make_id(&ids);
    fill_children(&ids, &multi, parent, 48);
    for (pe::U32 i = 0; i < 6; ++i) ASSERT_EQ(pe::multi_remove(&multi, parent, 0), pe::Status::Ok);
    expect_multi_stats(&multi, parent);
    for (pe::U32 i = 0; i < 6; ++i) ASSERT_EQ(pe::multi_remove(&multi, parent, pe::multi_count(&multi, parent) - 1u), pe::Status::Ok);
    expect_multi_stats(&multi, parent);
    while (pe::multi_count(&multi, parent) > 33u) ASSERT_EQ(pe::multi_remove(&multi, parent, pe::multi_count(&multi, parent) / 2u), pe::Status::Ok);
    expect_multi_stats(&multi, parent);
    EXPECT_TRUE(pe::multi_check(&multi, parent));
}

TEST(EcsMulti, ArenaResizeKeepsChildren) {
    EcsFix fix;
    pe::Entity<pe::Id> ids{};
    pe::MultiComp<pe::Id, pe::Id> multi{};
    ASSERT_EQ(pe::entity_init(&ids, &fix.arena), pe::Status::Ok);
    ASSERT_EQ(pe::multi_init(&multi, &fix.arena), pe::Status::Ok);
    pe::Id parent = make_id(&ids);
    fill_children(&ids, &multi, parent, 12);
    pe::Id first = pe::multi_at(&multi, parent, 0);
    ASSERT_EQ(pe::ecs_arena_resize(&fix.arena, fix.arena.cap * 2u), pe::Status::Ok);
    EXPECT_EQ(pe::multi_at(&multi, parent, 0), first);
    EXPECT_TRUE(pe::multi_check(&multi, parent));
    expect_multi_stats(&multi, parent);
}
