// Compares find() in the current in-memory B-tree with a frozen copy of the
// original implementation. See the Benchmark section of README.md.

#include "baseline_btree.h"
#include <utec/memory/btree.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <random>
#include <string>
#include <type_traits>
#include <vector>

namespace {

constexpr std::uint64_t SEED = 20240607;
constexpr std::size_t QUERY_COUNT = 200'000;
// Even, so that each version goes first equally often.
constexpr int REPETITIONS = 10;
constexpr std::size_t STRING_KEY_WIDTH = 10;

static_assert(QUERY_COUNT % 2 == 0, "the mixed set needs exactly half hits");
static_assert(REPETITIONS % 2 == 0);

struct query_mix {
  const char *name;
  std::size_t hits;
};

constexpr std::array<query_mix, 3> MIXES{{
    {"hit", QUERY_COUNT},
    {"miss", 0},
    {"mixed", QUERY_COUNT / 2},
}};

template <class Key> constexpr const char *key_name() {
  if constexpr (std::is_same_v<Key, int>) {
    return "int";
  } else {
    static_assert(std::is_same_v<Key, std::string>);
    return "string";
  }
}

template <class Key> Key make_key(int number) {
  if constexpr (std::is_same_v<Key, int>) {
    return number;
  } else {
    // Zero padding makes lexical order agree with numeric order.
    const std::string digits = std::to_string(number);
    return std::string(STRING_KEY_WIDTH - digits.size(), '0') + digits;
  }
}

// Stored keys are the even numbers in [0, 2 * key_count); misses are the odd
// numbers in the same range.
template <class Key>
std::vector<Key> make_queries(int key_count, std::size_t hits,
                              std::mt19937_64 &rng) {
  std::uniform_int_distribution<int> index(0, key_count - 1);
  std::vector<Key> queries;
  queries.reserve(QUERY_COUNT);
  for (std::size_t i = 0; i < QUERY_COUNT; ++i) {
    queries.push_back(make_key<Key>(2 * index(rng) + (i < hits ? 0 : 1)));
  }
  std::shuffle(queries.begin(), queries.end(), rng);
  return queries;
}

struct pass_result {
  std::size_t hits;
  double ns_per_find;
};

template <class Tree, class Key>
pass_result run_pass(Tree &tree, const std::vector<Key> &queries) {
  std::size_t hits = 0;
  const auto start = std::chrono::steady_clock::now();
  for (const Key &query : queries) {
    hits += tree.find(query) ? 1 : 0;
  }
  const auto stop = std::chrono::steady_clock::now();
  const std::chrono::duration<double, std::nano> elapsed = stop - start;
  return {hits, elapsed.count() / static_cast<double>(queries.size())};
}

// An untimed pass over the same tree precedes the timed one. Otherwise the cache
// state would depend on which tree ran last, and alternating the order would
// favour whichever version happens to go first. Returns the timed pass, or the
// warm-up if its hit count is already wrong.
template <class Tree, class Key>
pass_result run_warm_pass(Tree &tree, const std::vector<Key> &queries,
                          std::size_t expected_hits) {
  const pass_result warm_up = run_pass(tree, queries);
  return warm_up.hits == expected_hits ? run_pass(tree, queries) : warm_up;
}

double median(std::vector<double> samples) {
  std::sort(samples.begin(), samples.end());
  const std::size_t middle = samples.size() / 2;
  return samples.size() % 2 == 1
             ? samples[middle]
             : (samples[middle - 1] + samples[middle]) / 2.0;
}

void print_header() {
  std::cout << std::left << std::setw(8) << "key" << std::right << std::setw(6)
            << "order" << std::setw(10) << "keys" << std::setw(7) << "mix"
            << std::setw(10) << "hits" << std::setw(18) << "baseline ns/find"
            << std::setw(17) << "current ns/find" << std::setw(18)
            << "baseline/current" << std::endl;
}

// Returns false if any pass produced an unexpected hit count.
template <class Key, int Order> bool run_configuration(int key_count) {
  std::mt19937_64 rng(SEED);

  std::vector<int> numbers(static_cast<std::size_t>(key_count));
  for (int i = 0; i < key_count; ++i) {
    numbers[static_cast<std::size_t>(i)] = 2 * i;
  }
  std::shuffle(numbers.begin(), numbers.end(), rng);

  // Interleaved insertion gives both trees a similar heap layout.
  utec::memory_baseline::btree<Key, Order> baseline;
  utec::memory::btree<Key, Order> current;
  for (const int number : numbers) {
    const Key key = make_key<Key>(number);
    baseline.insert(key);
    current.insert(key);
  }

  bool all_matched = true;
  for (const query_mix &mix : MIXES) {
    const std::vector<Key> queries =
        make_queries<Key>(key_count, mix.hits, rng);
    std::vector<double> baseline_ns;
    std::vector<double> current_ns;
    bool matched = true;

    for (int repetition = 0; repetition < REPETITIONS; ++repetition) {
      pass_result old_pass{};
      pass_result new_pass{};
      if (repetition % 2 == 0) {
        old_pass = run_warm_pass(baseline, queries, mix.hits);
        new_pass = run_warm_pass(current, queries, mix.hits);
      } else {
        new_pass = run_warm_pass(current, queries, mix.hits);
        old_pass = run_warm_pass(baseline, queries, mix.hits);
      }

      if (old_pass.hits != new_pass.hits || old_pass.hits != mix.hits) {
        std::cerr << "hit count mismatch: key=" << key_name<Key>()
                  << " order=" << Order << " keys=" << key_count
                  << " mix=" << mix.name << " expected=" << mix.hits
                  << " baseline=" << old_pass.hits
                  << " current=" << new_pass.hits << std::endl;
        matched = false;
        break;
      }
      baseline_ns.push_back(old_pass.ns_per_find);
      current_ns.push_back(new_pass.ns_per_find);
    }
    if (!matched) {
      all_matched = false;
      continue;
    }

    const double old_median = median(baseline_ns);
    const double new_median = median(current_ns);
    std::cout << std::left << std::setw(8) << key_name<Key>() << std::right
              << std::setw(6) << Order << std::setw(10) << key_count
              << std::setw(7) << mix.name << std::setw(10) << mix.hits
              << std::fixed << std::setprecision(2) << std::setw(18)
              << old_median << std::setw(17) << new_median << std::setw(18)
              << old_median / new_median << std::endl;
  }
  return all_matched;
}

template <class Key, int... Orders> bool run_orders(int key_count) {
  bool matched = true;
  ((matched = run_configuration<Key, Orders>(key_count) && matched), ...);
  return matched;
}

} // namespace

int main() {
#if defined(__clang__)
  std::cout << "compiler: " << __VERSION__ << '\n';
#elif defined(__GNUC__)
  std::cout << "compiler: GCC " << __VERSION__ << '\n';
#else
  std::cout << "compiler: unknown\n";
#endif
  std::cout << "seed: " << SEED << '\n'
            << "queries per pass: " << QUERY_COUNT
            << ", timed repetitions: " << REPETITIONS << '\n'
            << "baseline/current above 1 means the current version is faster\n\n";
  print_header();

  bool matched = true;
  for (const int key_count : {10'000, 1'000'000}) {
    matched = run_orders<int, 3, 8, 16, 64, 256, 1024>(key_count) && matched;
  }
  matched = run_orders<std::string, 64, 256>(100'000) && matched;

  return matched ? EXIT_SUCCESS : EXIT_FAILURE;
}
