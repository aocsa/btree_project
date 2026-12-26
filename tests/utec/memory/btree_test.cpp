
// #include <utecdf/column/column.hpp>

#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <utec/memory/btree.h>
#include <fmt/core.h>

#include <algorithm>
#include <cstddef>
#include <random>
#include <string>
#include <utility>
#include <vector>

namespace {

// Defines only the two operators lookup may use.
struct MinimalKey {
    int number{};

    friend bool operator<(const MinimalKey &a, const MinimalKey &b) {
        return a.number < b.number;
    }
    friend bool operator==(const MinimalKey &a, const MinimalKey &b) {
        return a.number == b.number;
    }
};

// Lookup has always accepted keys whose operators are non-const members.
struct NonConstOperatorKey {
    int number{};

    bool operator<(const NonConstOperatorKey &other) {
        return number < other.number;
    }
    bool operator==(const NonConstOperatorKey &other) {
        return number == other.number;
    }
};

// Ordered by rank only, but equal only when the id matches too. This makes the
// position chosen among equivalent keys visible through find.
struct RankedKey {
    int rank{};
    int id{};

    friend bool operator<(const RankedKey &a, const RankedKey &b) {
        return a.rank < b.rank;
    }
    friend bool operator==(const RankedKey &a, const RankedKey &b) {
        return a.rank == b.rank && a.id == b.id;
    }
};

// The even numbers in [0, 2 * count), in a fixed shuffled order.
std::vector<int> shuffled_even_numbers(int count) {
    std::vector<int> numbers;
    for (int i = 0; i < count; ++i) {
        numbers.push_back(2 * i);
    }
    std::mt19937 rng(12345);
    std::shuffle(numbers.begin(), numbers.end(), rng);
    return numbers;
}

// Inserts even keys, then checks each of them and every odd neighbour, which
// includes values below the smallest and above the largest key.
template <class Key, int Order, class MakeKey>
void check_hits_and_misses(int count, MakeKey make_key) {
    utec::memory::btree<Key, Order> bt;
    const std::vector<int> numbers = shuffled_even_numbers(count);
    for (int number : numbers) {
        bt.insert(make_key(number));
    }
    for (int number : numbers) {
        EXPECT_TRUE(bt.find(make_key(number)))
            << "order " << Order << ", key " << number;
    }
    for (int number = -1; number < 2 * count; number += 2) {
        EXPECT_FALSE(bt.find(make_key(number)))
            << "order " << Order << ", key " << number;
    }
    for (int number : {-1000, 2 * count, 2 * count + 1000}) {
        EXPECT_FALSE(bt.find(make_key(number)))
            << "order " << Order << ", key " << number;
    }
}

template <int... Orders> void check_int_orders(int count) {
    (check_hits_and_misses<int, Orders>(count, [](int n) { return n; }), ...);
}

template <int Order> void check_duplicates() {
    utec::memory::btree<int, Order> bt;
    const std::vector<int> keys{10, 20, 30, 40, 50};
    // Enough copies of each key to fill several nodes on their own.
    const int repeats = 4 * (Order + 1);
    for (int i = 0; i < repeats; ++i) {
        for (int key : keys) {
            bt.insert(key);
        }
    }
    // Also a consecutive run of one key.
    for (int i = 0; i < repeats; ++i) {
        bt.insert(30);
    }
    for (int key : keys) {
        EXPECT_TRUE(bt.find(key)) << "order " << Order << ", key " << key;
        EXPECT_FALSE(bt.find(key - 1))
            << "order " << Order << ", key " << key - 1;
        EXPECT_FALSE(bt.find(key + 1))
            << "order " << Order << ", key " << key + 1;
    }
}

// Fills a single node with a run of equivalent keys between two other keys.
// Insertion puts each new key before its equivalents, so the last one inserted
// is first, and it is the only one that find compares with ==.
template <int Order> void check_first_equivalent_key() {
    for (int run = 1; run <= Order - 2; ++run) {
        utec::memory::btree<RankedKey, Order> bt;
        bt.insert({1, 0});
        bt.insert({3, 0});
        for (int id = 0; id < run; ++id) {
            bt.insert({2, id});
        }
        for (int id = 0; id < run; ++id) {
            EXPECT_EQ(bt.find({2, id}), id == run - 1)
                << "order " << Order << ", run " << run << ", id " << id;
        }
        EXPECT_TRUE(bt.find({1, 0})) << "order " << Order << ", run " << run;
        EXPECT_TRUE(bt.find({3, 0})) << "order " << Order << ", run " << run;
    }
}

template <int Order> void check_empty_and_moved_from() {
    SCOPED_TRACE(::testing::Message() << "order " << Order);
    using tree = utec::memory::btree<int, Order>;
    constexpr int count = 500;

    const auto expect_keys = [](tree &bt) {
        for (int number = 0; number < 2 * count; ++number) {
            EXPECT_EQ(bt.find(number), number % 2 == 0) << "key " << number;
        }
    };
    const auto expect_empty = [](tree &bt) {
        for (int number = -1; number <= 2 * count; ++number) {
            EXPECT_FALSE(bt.find(number)) << "key " << number;
        }
    };
    const auto expect_usable = [](tree &bt) {
        bt.insert(7);
        EXPECT_TRUE(bt.find(7));
        EXPECT_FALSE(bt.find(6));
        EXPECT_FALSE(bt.find(8));
    };

    tree source;
    expect_empty(source);
    for (int number : shuffled_even_numbers(count)) {
        source.insert(number);
    }

    tree constructed(std::move(source));
    expect_keys(constructed);
    expect_empty(source);
    expect_usable(source);

    tree assigned;
    assigned.insert(1);
    assigned = std::move(constructed);
    expect_keys(assigned);
    expect_empty(constructed);
    expect_usable(constructed);
}

} // namespace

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

TEST_F(MemoryBasedBtree, FindHitsAndMissesAcrossOrders) {
    // Orders 8 and 9 are the two sides of the linear/binary search cutoff.
    check_int_orders<2, 3, 8, 9, 16, 64, 65, 256>(20000);
}

TEST_F(MemoryBasedBtree, FindAtEverySmallNodeFill) {
    constexpr int order = 64;
    // The root first splits on insertion order + 1.
    constexpr int count = order + 6;
    utec::memory::btree<int, order> bt;
    const std::vector<int> numbers = shuffled_even_numbers(count);

    for (std::size_t inserted = 0; inserted <= numbers.size(); ++inserted) {
        if (inserted > 0) {
            bt.insert(numbers[inserted - 1]);
        }
        for (std::size_t i = 0; i < numbers.size(); ++i) {
            EXPECT_EQ(bt.find(numbers[i]), i < inserted)
                << "order " << order << ", inserted " << inserted << ", key "
                << numbers[i];
        }
        for (int number = -1; number <= 2 * count; number += 2) {
            EXPECT_FALSE(bt.find(number))
                << "order " << order << ", inserted " << inserted << ", key "
                << number;
        }
    }
}

TEST_F(MemoryBasedBtree, FindWithDuplicates) {
    check_duplicates<3>();
    check_duplicates<16>();
}

TEST_F(MemoryBasedBtree, FindComparesFirstEquivalentKey) {
    check_first_equivalent_key<8>();
    check_first_equivalent_key<64>();
}

TEST_F(MemoryBasedBtree, FindInEmptyAndMovedFromTrees) {
    check_empty_and_moved_from<3>();
    check_empty_and_moved_from<16>();
}

TEST_F(MemoryBasedBtree, FindMinimalKeyTypes) {
    check_hits_and_misses<MinimalKey, 16>(
        2000, [](int n) { return MinimalKey{n}; });
    check_hits_and_misses<NonConstOperatorKey, 16>(
        2000, [](int n) { return NonConstOperatorKey{n}; });
}

TEST_F(MemoryBasedBtree, FindStringKeys) {
    // The offset keeps every number positive, so zero padding makes lexical
    // order agree with numeric order.
    check_hits_and_misses<std::string, 16>(2000, [](int n) {
        const std::string digits = std::to_string(n + 1000);
        return std::string(10 - digits.size(), '0') + digits;
    });
}
