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

## eye

Живой глаз из символов, который следит за курсором (только Windows). Изображение считается по пикселям без готовых картинок и собирается из ASCII-символов.

```
cd eye
g++ -std=c++20 -O2 -static main.cpp -o eye -lgdi32
./eye
```

Управлять можно из консоли или из окна глаза. Клавиши: `A` стиль (символы или реализм), `1`-`5` цвет, `D` демон, `F` весь экран, `W` живые обои на рабочем столе (вернуться - ещё раз `W` или `Ctrl+Alt+W`), `Esc` выход. Щелчок мышью - ткнуть в глаз.
