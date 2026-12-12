#include <iostream>

#include "Index.h"
#include "List.h"

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "Использование: deduplicate_list <файл-список>\n";
        return 1;
    }

    try {
        List list(argv[1]);
        int before = list.size();

        if (before == 0) {
            std::cout << "Список уже пуст.\n";
            return 0;
        }

        Index index(list); // дубликаты отсеиваются при вставке в дерево

        List unique;
        index.extractToList(unique); // обратно в список: по возрастанию и без повторов
        unique.serialize(argv[1]);

        std::cout << "Было: " << before << ", стало: " << unique.size() << std::endl;
    } catch (const std::exception& e) {
        std::cerr << "Ошибка: " << e.what() << std::endl;
        return 1;
    }

    return 0;
}
