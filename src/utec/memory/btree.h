#pragma once

#include <algorithm>
#include <array>
#include <iostream>
#include <memory>
#include <utility>
#include <vector>

namespace utec {
namespace memory {

template <class T, int BTREE_ORDER = 3> class btree {
  enum state {
    BT_OVERFLOW,
    BT_UNDERFLOW,
    NORMAL,
  };

  struct node {
    int count{};
    std::array<T, BTREE_ORDER + 1> data{};
    std::array<std::unique_ptr<node>, BTREE_ORDER + 2> children{};

    void insert_in_node(int pos, const T &value) {
      for (int j = count; j > pos; --j) {
        data[j] = data[j - 1];
        children[j + 1] = std::move(children[j]);
      }
      data[pos] = value;
      ++count;
    }

    void erase_in_node(int pos) {
      for (int j = pos; j < count - 1; ++j) {
        data[j] = std::move(data[j + 1]);
        children[j + 1] = std::move(children[j + 2]);
      }
      children[count].reset();
      --count;
    }

    [[nodiscard]] bool is_overflow() const noexcept {
      return count > BTREE_ORDER;
    }
  };

  std::unique_ptr<node> root{std::make_unique<node>()};

  [[nodiscard]] static std::unique_ptr<node> clone(const node *source) {
    if (source == nullptr) {
      return nullptr;
    }

    auto result = std::make_unique<node>();
    result->count = source->count;
    result->data = source->data;
    for (int i = 0; i <= source->count; ++i) {
      result->children[i] = clone(source->children[i].get());
    }
    return result;
  }

  static_assert(BTREE_ORDER >= 3, "utec::memory::btree requires BTREE_ORDER >= 3");
  static constexpr int MIN_KEYS = (BTREE_ORDER + 1) / 2 - 1;

  void remove(node *ptr, const T &value) {
    int pos = 0;
    while (pos < ptr->count && ptr->data[pos] < value) {
      ++pos;
    }

    const bool is_leaf = ptr->children[0] == nullptr;
    if (pos < ptr->count && ptr->data[pos] == value) {
      if (is_leaf) {
        ptr->erase_in_node(pos);
        return;
      }
      // Assign before fix_child: a rotation may move data[pos] into a child.
      ptr->data[pos] = remove_max(ptr->children[pos].get());
    } else if (is_leaf) {
      return;
    } else {
      remove(ptr->children[pos].get(), value);
    }

    if (ptr->children[pos]->count < MIN_KEYS) {
      fix_child(ptr, pos);
    }
  }

  T remove_max(node *ptr) {
    const int last = ptr->count;
    if (ptr->children[0] == nullptr) {
      --ptr->count;
      return ptr->data[last - 1];
    }

    T value = remove_max(ptr->children[last].get());
    if (ptr->children[last]->count < MIN_KEYS) {
      fix_child(ptr, last);
    }
    return value;
  }

  void fix_child(node *parent, int i) {
    node *child = parent->children[i].get();

    if (i > 0 && parent->children[i - 1]->count > MIN_KEYS) {
      node *left = parent->children[i - 1].get();
      for (int j = child->count; j > 0; --j) {
        child->data[j] = std::move(child->data[j - 1]);
      }
      for (int j = child->count + 1; j > 0; --j) {
        child->children[j] = std::move(child->children[j - 1]);
      }
      child->data[0] = parent->data[i - 1];
      child->children[0] = std::move(left->children[left->count]);
      parent->data[i - 1] = left->data[left->count - 1];
      --left->count;
      ++child->count;
      return;
    }

    if (i < parent->count && parent->children[i + 1]->count > MIN_KEYS) {
      node *right = parent->children[i + 1].get();
      child->data[child->count] = parent->data[i];
      child->children[child->count + 1] = std::move(right->children[0]);
      parent->data[i] = right->data[0];
      for (int j = 0; j < right->count - 1; ++j) {
        right->data[j] = std::move(right->data[j + 1]);
      }
      for (int j = 0; j < right->count; ++j) {
        right->children[j] = std::move(right->children[j + 1]);
      }
      --right->count;
      ++child->count;
      return;
    }

    const int k = i > 0 ? i - 1 : i;
    node *left = parent->children[k].get();
    node *right = parent->children[k + 1].get();
    left->data[left->count] = parent->data[k];
    for (int j = 0; j < right->count; ++j) {
      left->data[left->count + 1 + j] = std::move(right->data[j]);
    }
    for (int j = 0; j <= right->count; ++j) {
      left->children[left->count + 1 + j] = std::move(right->children[j]);
    }
    left->count += 1 + right->count;
    // Destroys right; no sibling pointer may be used past this line.
    parent->erase_in_node(k);
  }

  void collect(const node *ptr, std::vector<T> &out) const {
    if (ptr == nullptr) {
      return;
    }
    for (int i = 0; i < ptr->count; ++i) {
      collect(ptr->children[i].get(), out);
      out.push_back(ptr->data[i]);
    }
    collect(ptr->children[ptr->count].get(), out);
  }

  bool check_node(const node *ptr, bool is_root, int depth,
                  int &leaf_depth) const {
    if (ptr->count > BTREE_ORDER) {
      return false;
    }
    if (!is_root && ptr->count < MIN_KEYS) {
      return false;
    }

    if (ptr->children[0] == nullptr) {
      for (const auto &c : ptr->children) {
        if (c != nullptr) {
          return false;
        }
      }
      if (leaf_depth == -1) {
        leaf_depth = depth;
      }
      return leaf_depth == depth;
    }

    if (ptr->count < 1) {
      return false;
    }
    for (int i = 0; i < BTREE_ORDER + 2; ++i) {
      if ((i <= ptr->count) != (ptr->children[i] != nullptr)) {
        return false;
      }
    }
    for (int i = 0; i <= ptr->count; ++i) {
      if (!check_node(ptr->children[i].get(), false, depth + 1, leaf_depth)) {
        return false;
      }
    }
    return true;
  }

public:
  btree() = default;

  btree(const btree &other) : root{clone(other.root.get())} {}

  btree &operator=(const btree &other) {
    if (this != &other) {
      auto copy = clone(other.root.get());
      root = std::move(copy);
    }
    return *this;
  }

  btree(btree &&) noexcept = default;
  btree &operator=(btree &&) noexcept = default;

  void insert(const T &value) {
    if (root == nullptr) {
      root = std::make_unique<node>();
    }

    const int insertion_state = insert(root.get(), value);
    if (insertion_state == BT_OVERFLOW) {
      split_root(root.get(), value);
    }
  }

  int insert(node *ptr, const T &value) {
    int pos = 0;
    while (pos < ptr->count && ptr->data[pos] < value) {
      ++pos;
    }

    if (ptr->children[pos] != nullptr) {
      const int insertion_state = insert(ptr->children[pos].get(), value);
      if (insertion_state == BT_OVERFLOW) {
        split(ptr, pos);
      }
    } else {
      ptr->insert_in_node(pos, value);
    }

    return ptr->is_overflow() ? BT_OVERFLOW : NORMAL;
  }

  void split(node *ptr, int pos) {
    auto node_in_overflow = std::move(ptr->children[pos]);
    auto child1 = std::make_unique<node>();
    auto child2 = std::make_unique<node>();

    int iter = 0;
    int i = 0;
    for (; iter < BTREE_ORDER / 2; ++i, ++iter) {
      child1->children[i] =
          std::move(node_in_overflow->children[iter]);
      child1->data[i] = node_in_overflow->data[iter];
      ++child1->count;
    }
    child1->children[i] = std::move(node_in_overflow->children[iter]);

    const T promoted_value = node_in_overflow->data[iter];
    ++iter;

    for (i = 0; iter < BTREE_ORDER + 1; ++i, ++iter) {
      child2->children[i] =
          std::move(node_in_overflow->children[iter]);
      child2->data[i] = node_in_overflow->data[iter];
      ++child2->count;
    }
    child2->children[i] = std::move(node_in_overflow->children[iter]);

    for (int j = ptr->count; j > pos; --j) {
      ptr->data[j] = std::move(ptr->data[j - 1]);
    }
    for (int j = ptr->count + 1; j > pos + 1; --j) {
      ptr->children[j] = std::move(ptr->children[j - 1]);
    }

    ptr->data[pos] = promoted_value;
    ptr->children[pos] = std::move(child1);
    ptr->children[pos + 1] = std::move(child2);
    ++ptr->count;
  }

  void split_root(node *ptr, [[maybe_unused]] const T &value) {
    auto child1 = std::make_unique<node>();
    auto child2 = std::make_unique<node>();

    int iter = 0;
    int i = 0;
    for (; iter < BTREE_ORDER / 2; ++i, ++iter) {
      child1->children[i] = std::move(ptr->children[iter]);
      child1->data[i] = ptr->data[iter];
      ++child1->count;
    }
    child1->children[i] = std::move(ptr->children[iter]);

    const T promoted_value = ptr->data[iter];
    ++iter;

    for (i = 0; iter < BTREE_ORDER + 1; ++i, ++iter) {
      child2->children[i] = std::move(ptr->children[iter]);
      child2->data[i] = ptr->data[iter];
      ++child2->count;
    }
    child2->children[i] = std::move(ptr->children[iter]);

    ptr->data[0] = promoted_value;
    ptr->children[0] = std::move(child1);
    ptr->children[1] = std::move(child2);
    ptr->count = 1;
  }

  void remove(const T &value) {
    if (root == nullptr) {
      return;
    }
    remove(root.get(), value);
    if (root->count == 0 && root->children[0] != nullptr) {
      root = std::move(root->children[0]);
    }
  }

  [[nodiscard]] std::vector<T> to_vector() const {
    std::vector<T> out;
    collect(root.get(), out);
    return out;
  }

  [[nodiscard]] bool check_invariants() const {
    if (root == nullptr) {
      return true;
    }
    int leaf_depth = -1;
    return check_node(root.get(), true, 0, leaf_depth) &&
           std::ranges::is_sorted(to_vector());
  }

  bool find(const T &value) { return find(root.get(), value); }

  bool find(node *ptr, const T &value) {
    if (ptr == nullptr) {
      return false;
    }

    int pos = 0;
    while (pos < ptr->count && ptr->data[pos] < value) {
      ++pos;
    }
    if (pos < ptr->count && ptr->data[pos] == value) {
      return true;
    }
    return find(ptr->children[pos].get(), value);
  }

  void print() {
    print(root.get(), 0);
    std::cout << "________________________\n";
  }

  void print(node *ptr, int level) {
    if (ptr == nullptr) {
      return;
    }

    int i = ptr->count - 1;
    for (; i >= 0; --i) {
      print(ptr->children[i + 1].get(), level + 1);

      for (int k = 0; k < level; ++k) {
        std::cout << "    ";
      }
      std::cout << ptr->data[i] << '\n';
    }
    print(ptr->children[i + 1].get(), level + 1);
  }
};

} // namespace memory
} // namespace utec
