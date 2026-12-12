#ifndef IDX_LST_LIST_H
#define IDX_LST_LIST_H

class List {
public:
    struct Node {
        int value;
        Node* next;
    };

    List() = default;
    explicit List(const char* filename);
    ~List();

    List(const List&) = delete;
    List& operator=(const List&) = delete;

    void add(int value);
    int size() const { return size_; }
    bool empty() const { return size_ == 0; }

    void serialize(const char* filename) const;

    Node* begin() const { return head_; }

private:
    Node* head_ = nullptr;
    Node* tail_ = nullptr;
    int size_ = 0;
};

#endif // IDX_LST_LIST_H
