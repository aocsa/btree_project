
// #include <utecdf/column/column.hpp>

#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <utec/memory/btree.h>
#include <fmt/core.h>

#include <random>
#include <set>
#include <vector>

struct MemoryBasedBtree : public ::testing::Test
{
};

TEST_F(MemoryBasedBtree, TestA) {
    using namespace utec::memory;

    btree<int> bt;
    std::string values = "zxcnmvafjdaqpirue";
    for(auto c : values) {
       bt.insert((int)c);
       bt.print();
    }
    bt.print();
}

TEST_F(MemoryBasedBtree, FindExistingKeys) {
    using namespace utec::memory;
    btree<int> bt;
    for (int v : {10, 20, 30, 40, 50}) {
        bt.insert(v);
    }
    EXPECT_TRUE(bt.find(10));
    EXPECT_TRUE(bt.find(30));
    EXPECT_TRUE(bt.find(50));
}

TEST_F(MemoryBasedBtree, FindMissingKeys) {
    using namespace utec::memory;
    btree<int> bt;
    for (int v : {10, 20, 30}) {
        bt.insert(v);
    }
    EXPECT_FALSE(bt.find(0));
    EXPECT_FALSE(bt.find(15));
    EXPECT_FALSE(bt.find(99));
}

namespace {

utec::memory::btree<int> one_to_seven() {
    utec::memory::btree<int> bt;
    for (int v = 1; v <= 7; ++v) {
        bt.insert(v);
    }
    return bt;
}

template <int ORDER>
void run_random_ops(unsigned seed) {
    utec::memory::btree<int, ORDER> bt;
    std::multiset<int> ms;
    std::mt19937 rng(seed);
    std::uniform_int_distribution<int> key(0, 49), op(0, 1);
    for (int step = 0; step < 5000; ++step) {
        SCOPED_TRACE(::testing::Message() << "order=" << ORDER << " seed=" << seed << " step=" << step);
        int k = key(rng);
        if (op(rng)) {
            bt.insert(k);
            ms.insert(k);
        } else {
            bt.remove(k);
            if (auto it = ms.find(k); it != ms.end()) {
                ms.erase(it);
            }
        }
        ASSERT_TRUE(bt.check_invariants());
        ASSERT_EQ(bt.to_vector(), std::vector<int>(ms.begin(), ms.end()));
    }
    while (!ms.empty()) {
        SCOPED_TRACE(::testing::Message() << "order=" << ORDER << " seed=" << seed << " drain size=" << ms.size());
        int k = *ms.begin();
        bt.remove(k);
        ms.erase(ms.begin());
        ASSERT_TRUE(bt.check_invariants());
        ASSERT_EQ(bt.to_vector(), std::vector<int>(ms.begin(), ms.end()));
    }
    ASSERT_TRUE(bt.to_vector().empty());
}

template <int ORDER>
void run_remove_all() {
    utec::memory::btree<int, ORDER> bt;
    for (int round = 0; round < 2; ++round) {
        SCOPED_TRACE(::testing::Message() << "order=" << ORDER << " round=" << round);
        for (int v = 1; v <= 200; ++v) {
            bt.insert(v);
        }
        ASSERT_TRUE(bt.check_invariants());
        for (int i = 1; i <= 200; ++i) {
            int v = round == 0 ? i : 201 - i;
            bt.remove(v);
            ASSERT_TRUE(bt.check_invariants()) << "after removing " << v;
            ASSERT_FALSE(bt.find(v));
            ASSERT_EQ(bt.to_vector().size(), static_cast<std::size_t>(200 - i));
        }
        ASSERT_TRUE(bt.to_vector().empty());
    }
    bt.insert(42);
    ASSERT_EQ(bt.to_vector(), std::vector<int>{42});
    ASSERT_TRUE(bt.check_invariants());
}

} // namespace

TEST_F(MemoryBasedBtree, RemoveLeafKeyWithoutUnderflow) {
    using namespace utec::memory;
    auto bt = one_to_seven();
    bt.remove(7);
    EXPECT_TRUE(bt.check_invariants());
    EXPECT_EQ(bt.to_vector(), (std::vector<int>{1, 2, 3, 4, 5, 6}));
    EXPECT_FALSE(bt.find(7));
}

TEST_F(MemoryBasedBtree, RemoveInternalKeyUsesPredecessor) {
    using namespace utec::memory;
    auto bt = one_to_seven();
    bt.remove(4);
    EXPECT_TRUE(bt.check_invariants());
    EXPECT_EQ(bt.to_vector(), (std::vector<int>{1, 2, 3, 5, 6, 7}));
    EXPECT_FALSE(bt.find(4));
    EXPECT_TRUE(bt.find(3));
}

TEST_F(MemoryBasedBtree, RemoveBorrowsFromRightSibling) {
    using namespace utec::memory;
    auto bt = one_to_seven();
    bt.remove(3);
    EXPECT_TRUE(bt.check_invariants());
    EXPECT_EQ(bt.to_vector(), (std::vector<int>{1, 2, 4, 5, 6, 7}));
    EXPECT_FALSE(bt.find(3));
}

TEST_F(MemoryBasedBtree, RemoveMergesAndBorrowsLeftThenCollapsesRoot) {
    using namespace utec::memory;
    auto bt = one_to_seven();
    bt.remove(1);
    ASSERT_TRUE(bt.check_invariants());
    EXPECT_EQ(bt.to_vector(), (std::vector<int>{2, 3, 4, 5, 6, 7}));
    for (int v : {5, 6, 7}) {
        bt.remove(v);
        ASSERT_TRUE(bt.check_invariants()) << "after removing " << v;
    }
    EXPECT_EQ(bt.to_vector(), (std::vector<int>{2, 3, 4}));
    bt.remove(2);
    EXPECT_TRUE(bt.check_invariants());
    EXPECT_EQ(bt.to_vector(), (std::vector<int>{3, 4}));
    EXPECT_TRUE(bt.find(3));
    EXPECT_TRUE(bt.find(4));
}

TEST_F(MemoryBasedBtree, RemoveFromEmptyTree) {
    using namespace utec::memory;
    btree<int> bt;
    bt.remove(1);
    EXPECT_TRUE(bt.check_invariants());
    EXPECT_TRUE(bt.to_vector().empty());
}

TEST_F(MemoryBasedBtree, RemoveMissingKeyIsNoOp) {
    using namespace utec::memory;
    btree<int> bt;
    for (int v : {10, 20, 30, 40, 50}) {
        bt.insert(v);
    }
    const auto before = bt.to_vector();
    for (int v : {0, 15, 35, 99}) {
        bt.remove(v);
    }
    EXPECT_EQ(bt.to_vector(), before);
    EXPECT_TRUE(bt.check_invariants());
    EXPECT_TRUE(bt.find(10));
    EXPECT_TRUE(bt.find(50));
}

TEST_F(MemoryBasedBtree, RemoveDuplicatesOneCopyAtATime) {
    using namespace utec::memory;
    btree<int> bt;
    for (int i = 0; i < 4; ++i) {
        bt.insert(5);
    }
    ASSERT_EQ(bt.to_vector().size(), 4u);
    for (int i = 3; i >= 0; --i) {
        bt.remove(5);
        ASSERT_TRUE(bt.check_invariants());
        EXPECT_EQ(bt.to_vector(), std::vector<int>(static_cast<std::size_t>(i), 5));
        EXPECT_EQ(bt.find(5), i > 0);
    }
}

TEST_F(MemoryBasedBtree, RemoveAllKeysOrders3To5) {
    using namespace utec::memory;
    ASSERT_NO_FATAL_FAILURE(run_remove_all<3>());
    ASSERT_NO_FATAL_FAILURE(run_remove_all<4>());
    ASSERT_NO_FATAL_FAILURE(run_remove_all<5>());
}

TEST_F(MemoryBasedBtree, RandomInsertRemoveMatchesMultiset) {
    using namespace utec::memory;
    for (unsigned seed : {1u, 2u, 3u}) {
        ASSERT_NO_FATAL_FAILURE(run_random_ops<3>(seed));
        ASSERT_NO_FATAL_FAILURE(run_random_ops<4>(seed));
        ASSERT_NO_FATAL_FAILURE(run_random_ops<5>(seed));
    }
}

// clone copies only children[0..count]; stale slots left by remove must not leak into a copy.
TEST_F(MemoryBasedBtree, CopyAfterRemoveIsIndependent) {
    using namespace utec::memory;
    btree<int> bt;
    for (int v = 1; v <= 50; ++v) {
        bt.insert(v);
    }
    for (int v = 1; v <= 50; v += 2) {
        bt.remove(v);
    }
    btree<int> copy(bt);
    ASSERT_TRUE(copy.check_invariants());
    EXPECT_EQ(copy.to_vector(), bt.to_vector());

    for (int v = 2; v <= 50; v += 2) {
        copy.remove(v);
        ASSERT_TRUE(copy.check_invariants()) << "after removing " << v;
    }
    EXPECT_TRUE(copy.to_vector().empty());
    EXPECT_EQ(bt.to_vector().size(), 25u);
    EXPECT_TRUE(bt.check_invariants());
    EXPECT_TRUE(bt.find(50));
}
