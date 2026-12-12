#include <cstdint>
#include <fstream>
#include <iostream>

#pragma pack(push, 1)
struct BitmapFileHeader {
    char signature[2];
    uint32_t file_size;
    uint16_t reserved1;
    uint16_t reserved2;
    uint32_t data_offset;
};

struct BitmapInfoHeader {
    uint32_t header_size;
    int32_t width;
    int32_t height;
    uint16_t planes;
    uint16_t bits_per_pixel;
    uint32_t compression;
    uint32_t image_size;
    int32_t x_pixels_per_meter;
    int32_t y_pixels_per_meter;
    uint32_t colors_used;
    uint32_t important_colors;
};
#pragma pack(pop)

static bool load_file_bytes(const char* path, unsigned char* buffer, const int size) {
    std::ifstream file(path, std::ios::binary);
    if (!file.is_open()) { return false; }
    file.read(reinterpret_cast<char*>(buffer), size);
    return true;
}

int main(const int argc, char** argv) {
    const char* path = argc > 1 ? argv[1] : "image.bmp";

    constexpr int headers_size = sizeof(BitmapFileHeader) + sizeof(BitmapInfoHeader);
    unsigned char headers[headers_size];

    if (!load_file_bytes(path, headers, headers_size)) {
        std::cout << "Не удалось открыть файл: " << path << std::endl;
        return 1;
    }

    const auto* file_header = reinterpret_cast<BitmapFileHeader*>(headers);
    const auto* info_header = reinterpret_cast<BitmapInfoHeader*>(headers + sizeof(BitmapFileHeader));

    if (file_header->signature[0] != 'B' || file_header->signature[1] != 'M') {
        std::cout << "Это не BMP-файл: " << path << std::endl;
        return 1;
    }

    std::cout << "Файл: " << path << std::endl;
    std::cout << "Сигнатура: " << file_header->signature[0] << file_header->signature[1] << std::endl;
    std::cout << "Размер файла: " << file_header->file_size << " байт" << std::endl;
    std::cout << "Смещение до данных пикселей: " << file_header->data_offset << " байт" << std::endl;
    std::cout << "Размер info-заголовка: " << info_header->header_size << " байт" << std::endl;
    std::cout << "Ширина: " << info_header->width << " px" << std::endl;
    std::cout << "Высота: " << info_header->height << " px" << std::endl;
    std::cout << "Плоскостей: " << info_header->planes << std::endl;
    std::cout << "Бит на пиксель: " << info_header->bits_per_pixel << std::endl;
    std::cout << "Сжатие: " << info_header->compression << std::endl;
    std::cout << "Размер данных изображения: " << info_header->image_size << " байт" << std::endl;

    return 0;
}
