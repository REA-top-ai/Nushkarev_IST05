#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>

#include "List.h"

namespace {

int parseInt(const char* text) {
    char* end = nullptr;
    long value = std::strtol(text, &end, 10);
    if (end == text || *end != '\0') {
        throw std::invalid_argument(std::string("не похоже на целое число: ") + text);
    }
    return static_cast<int>(value);
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::cerr << "Использование: list_builder <файл> <число1> <число2> ...\n";
        return 1;
    }

    try {
        List list;
        for (int i = 2; i < argc; ++i) {
            list.add(parseInt(argv[i]));
        }
        list.serialize(argv[1]);
        std::cout << "Сохранено " << (argc - 2) << " чисел в " << argv[1] << std::endl;
    } catch (const std::exception& e) {
        std::cerr << "Ошибка: " << e.what() << std::endl;
        return 1;
    }

    return 0;
}
