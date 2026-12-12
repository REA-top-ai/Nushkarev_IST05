#include <iostream>

#include "Index.h"
#include "List.h"

int main(int argc, char** argv) {
    if (argc != 3) {
        std::cerr << "Использование: index_builder <файл-список> <файл-индекс>\n";
        return 1;
    }

    try {
        List list(argv[1]);
        if (list.empty()) {
            std::cerr << "Ошибка: список пуст, строить индекс не из чего\n";
            return 1;
        }

        Index index(list);
        index.serialize(argv[2]);
        std::cout << "Индекс построен (" << index.size() << " уникальных значений) и сохранён в " << argv[2]
                   << std::endl;
    } catch (const std::exception& e) {
        std::cerr << "Ошибка: " << e.what() << std::endl;
        return 1;
    }

    return 0;
}
