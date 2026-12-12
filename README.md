# ИСТ05 Нушкарев Алексей Денисович

Задания по дисциплине программирования (C++).

## bitmap

Чтение и вывод заголовка BMP-файла. Путь к файлу передаётся первым аргументом.

```
cd bitmap
cmake -S . -B build -G Ninja
cmake --build build
./build/bitmap images/lena.bmp
```

## idx_lst

Список чисел + бинарное дерево поиска по нему (построение, поиск точного/ближайшего значения, удаление дублей).

```
cd idx_lst
cmake -S . -B build -G Ninja
cmake --build build
./build/list_builder.exe data.bin 121 43412 4433 5323 440
./build/index_builder.exe data.bin index.bin
./build/index_search.exe data.bin index.bin 4433
./build/deduplicate_list.exe data.bin
```
