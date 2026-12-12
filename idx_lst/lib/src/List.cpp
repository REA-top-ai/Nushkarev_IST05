#include "List.h"

#include <fstream>
#include <stdexcept>

List::List(const char* filename) {
    std::ifstream in(filename, std::ios::binary);
    if (!in.is_open()) {
        throw std::runtime_error(std::string("List: не удалось открыть файл для чтения: ") + filename);
    }

    int value;
    while (in.read(reinterpret_cast<char*>(&value), sizeof(int))) {
        add(value);
    }
}

List::~List() {
    Node* current = head_;
    while (current) {
        Node* next = current->next;
        delete current;
        current = next;
    }
}

void List::add(int value) {
    Node* node = new Node{value, nullptr};
    if (!head_) {
        head_ = tail_ = node;
    } else {
        tail_->next = node;
        tail_ = node;
    }
    ++size_;
}

void List::serialize(const char* filename) const {
    std::ofstream out(filename, std::ios::binary);
    if (!out.is_open()) {
        throw std::runtime_error(std::string("List: не удалось открыть файл для записи: ") + filename);
    }

    for (Node* current = head_; current; current = current->next) {
        out.write(reinterpret_cast<const char*>(&current->value), sizeof(int));
    }
}
