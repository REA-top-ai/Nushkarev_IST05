#include <cstdlib>
#include <iostream>

#include "Index.h"
#include "List.h"

int main(int argc, char** argv) {
    if (argc != 4) {
        std::cerr << "Использование: index_search <файл-список> <файл-индекс> <число>\n";
        return 1;
    }

    try {
        List list(argv[1]);
        Index index(argv[2]);

        if (list.size() < index.size()) {
            std::cerr << "Предупреждение: в индексе больше значений, чем в списке — "
                         "похоже, файлы не соответствуют друг другу\n";
        }

        int target = std::atoi(argv[3]);
        SearchResult result = index.search(target);

        if (result.has_exact) {
            std::cout << "Найдено точное совпадение: " << result.exact << std::endl;
        } else {
            std::cout << "Точного совпадения для " << target << " нет.\n";
            if (result.has_lower) std::cout << "Ближайшее меньшее: " << result.lower << std::endl;
            if (result.has_higher) std::cout << "Ближайшее большее: " << result.higher << std::endl;
        }
    } catch (const std::exception& e) {
        std::cerr << "Ошибка: " << e.what() << std::endl;
        return 1;
    }

    return 0;
}
