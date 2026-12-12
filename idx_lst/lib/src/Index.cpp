#include "Index.h"

#include <fstream>
#include <stdexcept>

Index::Index(const List& list) {
    for (List::Node* n = list.begin(); n; n = n->next) {
        if (insert(root_, n->value)) {
            ++size_;
        }
    }
}

Index::Index(const char* filename) {
    std::ifstream in(filename, std::ios::binary);
    if (!in.is_open()) {
        throw std::runtime_error(std::string("Index: не удалось открыть файл для чтения: ") + filename);
    }

    int count = 0;
    in.read(reinterpret_cast<char*>(&count), sizeof(int));
    if (!in || count < 0) {
        throw std::runtime_error("Index: повреждённый файл индекса");
    }

    std::vector<int> values(count);
    if (count > 0 && !in.read(reinterpret_cast<char*>(values.data()), count * sizeof(int))) {
        throw std::runtime_error("Index: не удалось прочитать данные индекса");
    }

    root_ = buildBalanced(values, 0, static_cast<int>(values.size()) - 1);
    size_ = count;
}

Index::~Index() {
    destroy(root_);
}

void Index::destroy(Node* node) {
    if (!node) return;
    destroy(node->left);
    destroy(node->right);
    delete node;
}

bool Index::insert(Node*& node, int value) {
    if (!node) {
        node = new Node{value, nullptr, nullptr};
        return true;
    }
    if (value < node->value) return insert(node->left, value);
    if (value > node->value) return insert(node->right, value);
    return false; // такое значение уже есть в дереве — дубликат отбрасываем
}

void Index::collect(Node* node, std::vector<int>& values) const {
    if (!node) return;
    collect(node->left, values);
    values.push_back(node->value);
    collect(node->right, values);
}

Index::Node* Index::buildBalanced(const std::vector<int>& values, int lo, int hi) {
    if (lo > hi) return nullptr;
    int mid = lo + (hi - lo) / 2;
    Node* node = new Node{values[mid], nullptr, nullptr};
    node->left = buildBalanced(values, lo, mid - 1);
    node->right = buildBalanced(values, mid + 1, hi);
    return node;
}

void Index::searchRecursive(const Node* node, int target, SearchResult& result) const {
    if (!node) return;

    if (node->value == target) {
        result.has_exact = true;
        result.exact = target;
        return;
    }

    if (node->value < target) {
        result.has_lower = true;
        result.lower = node->value;
        searchRecursive(node->right, target, result);
    } else {
        result.has_higher = true;
        result.higher = node->value;
        searchRecursive(node->left, target, result);
    }
}

SearchResult Index::search(int target) const {
    SearchResult result;
    searchRecursive(root_, target, result);
    return result;
}

void Index::serialize(const char* filename) const {
    std::vector<int> values;
    collect(root_, values);

    std::ofstream out(filename, std::ios::binary);
    if (!out.is_open()) {
        throw std::runtime_error(std::string("Index: не удалось открыть файл для записи: ") + filename);
    }

    int count = static_cast<int>(values.size());
    out.write(reinterpret_cast<const char*>(&count), sizeof(int));
    out.write(reinterpret_cast<const char*>(values.data()), count * sizeof(int));
}

void Index::extractToList(List& list) const {
    std::vector<int> values;
    collect(root_, values);
    for (int v : values) {
        list.add(v);
    }
}
