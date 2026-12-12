#ifndef IDX_LST_INDEX_H
#define IDX_LST_INDEX_H

#include <vector>

#include "List.h"
#include "SearchResult.h"

class Index {
public:
    explicit Index(const List& list);
    explicit Index(const char* filename);
    ~Index();

    Index(const Index&) = delete;
    Index& operator=(const Index&) = delete;

    SearchResult search(int target) const;
    void serialize(const char* filename) const;
    void extractToList(List& list) const;

    int size() const { return size_; }

private:
    struct Node {
        int value;
        Node* left = nullptr;
        Node* right = nullptr;
    };

    Node* root_ = nullptr;
    int size_ = 0;

    bool insert(Node*& node, int value);
    void destroy(Node* node);
    void collect(Node* node, std::vector<int>& values) const;
    Node* buildBalanced(const std::vector<int>& values, int lo, int hi);
    void searchRecursive(const Node* node, int target, SearchResult& result) const;
};

#endif // IDX_LST_INDEX_H
