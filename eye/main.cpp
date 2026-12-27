// Живой глаз: следит за курсором, моргает, пугается, засыпает и злится.
// Глаз считается по пикселям, а затем картинка собирается из символов (ASCII-графика).
//
// Сборка:  g++ -std=c++20 -O2 -static main.cpp -o eye -lgdi32
// Запуск:  .\eye.exe   (только Windows)

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <random>
#include <string>
#include <thread>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

// ===================== Настройки =====================

constexpr int WIDTH = 960; // размер картинки, окно её растягивает
constexpr int HEIGHT = 600;
constexpr float SCALE = 400.0f; // сколько пикселей в одной единице: от центра до уголка глаза
constexpr float CENTER_X = 480.0f;
constexpr float CENTER_Y = 310.0f;

constexpr float PI = 3.14159265f;
constexpr float BALL_RADIUS = 1.12f; // радиус глазного яблока
constexpr float IRIS_RADIUS = 0.40f; // радиус радужки относительно яблока

constexpr int IRIS_ANGLES = 1024; // размеры текстуры радужки
constexpr int IRIS_RINGS = 256;
constexpr int VEIN_SIZE = 1024; // размер карты сосудов

constexpr int CELL_WIDTH = 6; // один символ заменяет столько пикселей картинки
constexpr int CELL_HEIGHT = 10;
constexpr int GLYPH_WIDTH = 9; // размер самого символа на экране
constexpr int GLYPH_HEIGHT = 15;
constexpr int COLUMNS = WIDTH / CELL_WIDTH;
constexpr int ROWS = HEIGHT / CELL_HEIGHT;
constexpr int ASCII_WIDTH = COLUMNS * GLYPH_WIDTH;
constexpr int ASCII_HEIGHT = ROWS * GLYPH_HEIGHT;

constexpr float WINDOW_FRAME = 0.016f;    // 60 кадров в секунду
constexpr float WALLPAPER_FRAME = 0.033f; // на обоях хватит 30, чтобы не грузить процессор
constexpr int WALLPAPER_HOTKEY = 1;

constexpr float SLEEPY_AFTER = 8.0f; // через сколько секунд покоя глаз начинает засыпать
constexpr float SLEEP_AFTER = 14.0f;
constexpr int POKES_TO_DEMON = 4; // сколько раз надо ткнуть, чтобы он озверел
constexpr float DEMON_SECONDS = 15.0f;

// ===================== Математика =====================

struct Color {
    float r = 0;
    float g = 0;
    float b = 0;
};

Color operator*(const Color& c, float k) { return {c.r * k, c.g * k, c.b * k}; }
Color operator+(const Color& a, const Color& b) { return {a.r + b.r, a.g + b.g, a.b + b.b}; }

// Смешивание: k = 0 даёт a, k = 1 даёт b, между ними - плавный переход.
float mix(float a, float b, float k) { return a + (b - a) * k; }
Color mix(const Color& a, const Color& b, float k) { return a * (1 - k) + b * k; }

float clamp01(float x) { return std::clamp(x, 0.0f, 1.0f); }

// Плавно растёт от 0 до 1, пока x идёт от from до to.
float smooth(float from, float to, float x) {
    float k = clamp01((x - from) / (to - from));
    return k * k * (3 - 2 * k);
}

// Псевдослучайное число 0..1 для точки сетки: для одной точки всегда одно и то же.
float hash(int x, int y) {
    std::uint32_t h = static_cast<std::uint32_t>(x) * 374761393u + static_cast<std::uint32_t>(y) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<float>((h ^ (h >> 16)) & 0xFFFF) / 65535.0f;
}

// Плавный шум. period > 0 замыкает его по x, чтобы на радужке не было шва.
float noise(float x, float y, int period = 0) {
    int cell_x = static_cast<int>(std::floor(x));
    int cell_y = static_cast<int>(std::floor(y));
    float kx = smooth(0, 1, x - cell_x);
    float ky = smooth(0, 1, y - cell_y);
    int next_x = cell_x + 1;
    if (period > 0) {
        cell_x = ((cell_x % period) + period) % period;
        next_x = ((next_x % period) + period) % period;
    }
    float top = mix(hash(cell_x, cell_y), hash(next_x, cell_y), kx);
    float bottom = mix(hash(cell_x, cell_y + 1), hash(next_x, cell_y + 1), kx);
    return mix(top, bottom, ky);
}

// Несколько слоёв шума: крупные пятна плюс всё более мелкие детали.
float layered_noise(float x, float y) {
    return noise(x, y) * 0.5f + noise(x * 2, y * 2) * 0.27f + noise(x * 4, y * 4) * 0.15f + noise(x * 8, y * 8) * 0.08f;
}

// Переводит цвет 0..1 в формат Windows: по байту на красный, зелёный и синий.
std::uint32_t to_pixel(const Color& c) {
    std::uint32_t r = static_cast<std::uint32_t>(clamp01(c.r) * 255);
    std::uint32_t g = static_cast<std::uint32_t>(clamp01(c.g) * 255);
    std::uint32_t b = static_cast<std::uint32_t>(clamp01(c.b) * 255);
    return (r << 16) | (g << 8) | b;
}

class Random {
public:
    float range(float from, float to) { return std::uniform_real_distribution<float>(from, to)(engine_); }

private:
    std::mt19937 engine_{2026};
};

// ===================== Характер глаза =====================

enum Mood { CALM, SCARED, SLEEPY, SLEEPING, DEMON };

class Eye {
public:
    // look_x, look_y: куда смотреть, от -1 до 1. cursor_speed: скорость курсора в экранах за секунду.
    void update(float dt, float look_x, float look_y, float cursor_speed) {
        time_ += dt;
        idle_ = cursor_speed > 0.01f ? 0 : idle_ + dt;
        update_mood(dt, cursor_speed);
        update_gaze(dt, look_x, look_y);
        update_pupil(dt, look_x, look_y);
        update_lids(dt);

        irritation = std::max(mood_ == DEMON ? 1.0f : 0.0f, irritation - dt * 0.04f);
        demon = approach(demon, mood_ == DEMON ? 1.0f : 0.0f, dt * 2.5f);
        blood = mood_ == DEMON ? std::min(1.0f, blood + dt * 0.12f) : std::max(0.0f, blood - dt * 0.5f);
    }

    void poke() {
        ++pokes_;
        squeeze_ = 0.45f;
        irritation = std::min(1.0f, irritation + 0.3f);
        idle_ = 0;
        if (pokes_ >= POKES_TO_DEMON) {
            become_demon();
        } else if (mood_ != DEMON) {
            set_mood(SCARED);
        }
    }

    void toggle_demon() {
        if (mood_ == DEMON) {
            calm_down();
        } else {
            become_demon();
        }
    }

    Mood mood() const { return mood_; }

    // Всё, что нужно художнику, чтобы нарисовать кадр.
    float yaw = 0;         // поворот влево-вправо
    float pitch = 0;       // поворот вверх-вниз
    float pupil = 0.35f;   // размер зрачка относительно радужки
    float open = 0;        // насколько открыты веки: 0 закрыты, 1 открыты
    float irritation = 0;  // насколько глаз красный
    float demon = 0;       // насколько он превратился в демона
    float blood = 0;       // длина кровавых слёз

private:
    Mood mood_ = CALM;
    float mood_time_ = 0;
    float time_ = 0;
    float idle_ = 0;
    int pokes_ = 0;
    float squeeze_ = 0;
    float blink_ = 0;
    float next_blink_ = 2;
    float next_jump_ = 0;
    float jump_x_ = 0;
    float jump_y_ = 0;
    Random random_;

    // Плавно приближает значение к цели. Чем больше speed, тем быстрее.
    static float approach(float value, float target, float speed) {
        return value + (target - value) * (1 - std::exp(-speed));
    }

    void set_mood(Mood mood) {
        mood_ = mood;
        mood_time_ = 0;
    }

    void become_demon() {
        set_mood(DEMON);
        irritation = 1;
    }

    void calm_down() {
        pokes_ = 0;
        irritation = 0.5f;
        set_mood(CALM);
    }

    void update_mood(float dt, float cursor_speed) {
        mood_time_ += dt;
        switch (mood_) {
            case CALM:
                if (cursor_speed > 6) {
                    set_mood(SCARED);
                } else if (idle_ > SLEEPY_AFTER) {
                    set_mood(SLEEPY);
                }
                break;
            case SCARED:
                if (mood_time_ > 1.2f) {
                    set_mood(CALM);
                }
                break;
            case SLEEPY:
                if (idle_ == 0) {
                    set_mood(CALM);
                } else if (idle_ > SLEEP_AFTER) {
                    set_mood(SLEEPING);
                }
                break;
            case SLEEPING:
                if (idle_ == 0) {
                    set_mood(SCARED); // разбудили
                }
                break;
            case DEMON:
                if (mood_time_ > DEMON_SECONDS) {
                    calm_down();
                }
                break;
        }
    }

    void update_gaze(float dt, float look_x, float look_y) {
        // Живой глаз никогда не стоит неподвижно: он всё время делает крошечные скачки.
        next_jump_ -= dt;
        if (next_jump_ <= 0) {
            float size = mood_ == DEMON ? 0.035f : 0.012f;
            jump_x_ = random_.range(-size, size);
            jump_y_ = random_.range(-size, size);
            next_jump_ = mood_ == DEMON ? random_.range(0.04f, 0.15f) : random_.range(0.3f, 1.4f);
        }
        float speed = (mood_ == SLEEPY || mood_ == SLEEPING) ? 2.0f : 16.0f;
        yaw = approach(yaw, look_x * 0.62f + jump_x_, dt * speed);
        pitch = approach(pitch, look_y * 0.36f + jump_y_, dt * speed);
    }

    void update_pupil(float dt, float look_x, float look_y) {
        float closeness = 1 - clamp01(std::sqrt(look_x * look_x + look_y * look_y) * 1.6f);
        float target = 0.30f + closeness * 0.22f; // курсор близко - зрачок расширяется
        if (mood_ == SCARED) {
            target = 0.16f;
        } else if (mood_ == SLEEPY) {
            target = 0.48f;
        } else if (mood_ == DEMON) {
            target = 0.42f + 0.10f * std::sin(time_ * 7);
        }
        target += 0.012f * std::sin(time_ * 2.3f);
        pupil = approach(pupil, target, dt * 6);
    }

    void update_lids(float dt) {
        float target = 1;
        switch (mood_) {
            case CALM:     target = 1.0f; break;
            case SCARED:   target = 1.22f; break;
            case SLEEPY:   target = 0.42f + 0.10f * std::sin(time_ * 1.5f); break;
            case SLEEPING: target = 0.0f; break;
            case DEMON:    target = 1.12f; break;
        }
        target -= pitch * 0.35f; // когда глаз смотрит вниз, верхнее веко опускается

        next_blink_ -= dt;
        if (next_blink_ <= 0 && mood_ != SLEEPING) {
            blink_ = 0.16f;
            next_blink_ = random_.range(1.8f, 6.0f);
        }
        blink_ = std::max(0.0f, blink_ - dt);
        squeeze_ = std::max(0.0f, squeeze_ - dt);

        float speed = mood_ == SLEEPING ? 3.0f : 14.0f;
        if (blink_ > 0 || squeeze_ > 0) {
            target = 0;
            speed = 38;
        }
        open = std::clamp(approach(open, target, dt * speed), 0.0f, 1.3f);
    }
};

// ===================== Текстуры: считаются один раз при запуске =====================

class Textures {
public:
    Textures() : iris_(IRIS_ANGLES * IRIS_RINGS), veins_(VEIN_SIZE * VEIN_SIZE), skin_(WIDTH * HEIGHT) {
        make_iris();
        make_veins();
        make_skin();
    }

    // Яркость волокон радужки. angle от 0 до 1 по кругу, ring от 0 (зрачок) до 1 (край).
    float iris(float angle, float ring) const {
        float x = angle * IRIS_ANGLES;
        float y = clamp01(ring) * (IRIS_RINGS - 2);
        int x0 = static_cast<int>(x);
        int y0 = static_cast<int>(y);
        float kx = x - x0;
        int left = x0 % IRIS_ANGLES;
        int right = (x0 + 1) % IRIS_ANGLES;
        const float* row = &iris_[y0 * IRIS_ANGLES];
        const float* next = row + IRIS_ANGLES;
        return mix(mix(row[left], row[right], kx), mix(next[left], next[right], kx), y - y0);
    }

    float vein(float x, float y) const {
        int px = std::clamp(static_cast<int>((x * 0.5f + 0.5f) * VEIN_SIZE), 0, VEIN_SIZE - 1);
        int py = std::clamp(static_cast<int>((y * 0.5f + 0.5f) * VEIN_SIZE), 0, VEIN_SIZE - 1);
        return veins_[py * VEIN_SIZE + px];
    }

    float skin(int x, int y) const { return skin_[y * WIDTH + x]; }

private:
    std::vector<float> iris_;
    std::vector<float> veins_;
    std::vector<float> skin_;
    Random random_;

    void make_iris() {
        for (int y = 0; y < IRIS_RINGS; ++y) {
            float ring = static_cast<float>(y) / IRIS_RINGS;
            for (int x = 0; x < IRIS_ANGLES; ++x) {
                float angle = static_cast<float>(x) / IRIS_ANGLES;
                float bend = (noise(angle * 24, ring * 4, 24) - 0.5f) * 0.02f; // волокна чуть изогнуты

                // По углу шум частый, по радиусу редкий: получаются длинные тонкие волокна.
                float thick = noise((angle + bend) * 90, ring * 2.5f, 90);
                float thin = noise((angle + bend) * 240, ring * 5 + 40, 240);
                float value = std::pow(thick * 0.55f + thin * 0.45f, 1.6f) * 1.9f;

                // Тёмные ямки и светлое неровное кольцо вокруг зрачка.
                float pits = noise(angle * 22 + 7, ring * 5 + 90, 22);
                value *= 1 - 0.55f * smooth(0.62f, 0.85f, pits);
                float edge = 0.28f + (noise(angle * 40, 5, 40) - 0.5f) * 0.12f;
                value += 0.45f * std::exp(-std::pow((ring - edge) / 0.05f, 2.0f));
                iris_[y * IRIS_ANGLES + x] = value;
            }
        }
    }

    void draw_vein(float x, float y, float angle, float width, int branches) {
        while (width > 0.35f && std::sqrt(x * x + y * y) > IRIS_RADIUS + 0.06f) {
            int radius = static_cast<int>(width) + 2;
            int center_x = static_cast<int>((x * 0.5f + 0.5f) * VEIN_SIZE);
            int center_y = static_cast<int>((y * 0.5f + 0.5f) * VEIN_SIZE);
            for (int py = std::max(0, center_y - radius); py <= std::min(VEIN_SIZE - 1, center_y + radius); ++py) {
                for (int px = std::max(0, center_x - radius); px <= std::min(VEIN_SIZE - 1, center_x + radius); ++px) {
                    float distance = std::hypot(static_cast<float>(px - center_x), static_cast<float>(py - center_y));
                    float power = std::exp(-distance * distance / (width * width)) * std::min(1.0f, width * 0.55f);
                    float& cell = veins_[py * VEIN_SIZE + px];
                    cell = std::max(cell, power);
                }
            }
            angle += random_.range(-0.35f, 0.35f);
            x += std::cos(angle) * 0.004f;
            y += std::sin(angle) * 0.004f;
            width *= 0.988f;
            if (branches > 0 && random_.range(0, 1) < 0.035f) {
                draw_vein(x, y, angle + random_.range(-0.9f, 0.9f), width * 0.75f, branches - 1);
            }
        }
    }

    // Сосуды ползут от краёв глаза к радужке и ветвятся.
    void make_veins() {
        for (int i = 0; i < 80; ++i) {
            float side = i % 2 == 0 ? 0 : PI;
            float angle = side + random_.range(-0.9f, 0.9f);
            float distance = random_.range(0.80f, 0.99f);
            draw_vein(std::cos(angle) * distance, std::sin(angle) * distance, angle + PI, random_.range(1.0f, 2.6f), 3);
        }
    }

    // Кожа: шум - это высота, а разница высот соседних точек даёт свет и тень.
    void make_skin() {
        auto height = [](float x, float y) {
            float wrinkles = noise(x * 0.012f + noise(x * 0.01f, y * 0.01f) * 3, y * 0.09f);
            return layered_noise(x * 0.05f, y * 0.05f) * 1.6f + noise(x * 0.33f, y * 0.33f) * 0.55f + wrinkles * 0.5f;
        };
        for (int y = 0; y < HEIGHT; ++y) {
            for (int x = 0; x < WIDTH; ++x) {
                float fx = static_cast<float>(x);
                float fy = static_cast<float>(y);
                float slope = height(fx + 1.5f, fy + 1.5f) - height(fx, fy);
                float spots = layered_noise(fx * 0.012f + 50, fy * 0.012f);
                skin_[y * WIDTH + x] = 0.82f + slope * 0.55f + spots * 0.36f;
            }
        }
    }
};

// ===================== Художник: рисует кадр =====================

struct IrisColors {
    Color dark;
    Color light;
    Color center;
};

const IrisColors IRIS_COLORS[] = {
    {{0.16f, 0.00f, 0.00f}, {1.00f, 0.13f, 0.07f}, {1.00f, 0.42f, 0.22f}}, // красный
    {{0.03f, 0.10f, 0.20f}, {0.45f, 0.72f, 0.88f}, {0.72f, 0.58f, 0.30f}}, // голубой
    {{0.05f, 0.12f, 0.05f}, {0.48f, 0.66f, 0.30f}, {0.76f, 0.50f, 0.16f}}, // зелёный
    {{0.09f, 0.03f, 0.01f}, {0.62f, 0.34f, 0.12f}, {0.80f, 0.48f, 0.16f}}, // карий
    {{0.10f, 0.11f, 0.13f}, {0.70f, 0.74f, 0.78f}, {0.60f, 0.58f, 0.52f}}, // серый
};
const IrisColors DEMON_COLORS = {{0.22f, 0.00f, 0.00f}, {1.00f, 0.34f, 0.03f}, {1.00f, 0.85f, 0.20f}};

struct Lash {
    float position; // где растёт: от -1 до 1 вдоль века
    float length;
    float tilt;
    bool upper;
};

class Painter {
public:
    Painter() : pixels_(WIDTH * HEIGHT) { make_lashes(); }

    // ascii: рисуем для символов, тогда вместо кожи чёрный фон.
    void draw(const Eye& eye, int color_index, bool ascii) {
        ascii_ = ascii;
        prepare(eye, color_index);

        // Делим картинку на полосы, каждую полосу считает свой поток процессора.
        int count = std::clamp(static_cast<int>(std::thread::hardware_concurrency()), 1, 8);
        std::vector<std::thread> threads;
        for (int i = 0; i < count; ++i) {
            threads.emplace_back([this, &eye, i, count] { draw_rows(eye, HEIGHT * i / count, HEIGHT * (i + 1) / count); });
        }
        for (std::thread& thread : threads) {
            thread.join();
        }

        if (eye.blood > 0) {
            draw_blood(eye);
        }
        draw_lashes(eye);
    }

    const Color& at(int x, int y) const { return pixels_[y * WIDTH + x]; }

    void export_to(std::uint32_t* target) const {
        for (int i = 0; i < WIDTH * HEIGHT; ++i) {
            target[i] = to_pixel(pixels_[i]);
        }
    }

private:
    Textures textures_;
    std::vector<Color> pixels_;
    std::vector<Lash> lashes_;
    IrisColors colors_;
    bool ascii_ = true;

    // Границы век для каждого столбца картинки.
    float upper_[WIDTH] = {};
    float lower_[WIDTH] = {};
    float fold_[WIDTH] = {};

    float sin_yaw_ = 0, cos_yaw_ = 1, sin_pitch_ = 0, cos_pitch_ = 1;
    float glint_x_ = 0, glint_y_ = 0;

    // ---------- Форма век ----------

    static float upper_lid(float t, float open) {
        float skewed = t + 0.10f * (1 - t * t); // самая высокая точка чуть сдвинута к носу
        float arch = std::pow(std::max(0.0f, 1 - std::pow(std::fabs(skewed), 2.2f)), 0.85f);
        return mix(closed_line(t), corner_line(t) - 0.50f * arch, open);
    }

    static float lower_lid(float t, float open) {
        float arch = std::max(0.0f, 1 - std::pow(std::fabs(t), 2.4f));
        return mix(closed_line(t), corner_line(t) + 0.34f * arch, open);
    }

    static float corner_line(float t) { return -0.05f * t; }
    static float closed_line(float t) { return corner_line(t) + 0.24f * std::max(0.0f, 1 - t * t); }

    void prepare(const Eye& eye, int color_index) {
        const IrisColors& normal = IRIS_COLORS[color_index];
        colors_.dark = mix(normal.dark, DEMON_COLORS.dark, eye.demon);
        colors_.light = mix(normal.light, DEMON_COLORS.light, eye.demon);
        colors_.center = mix(normal.center, DEMON_COLORS.center, eye.demon);

        for (int x = 0; x < WIDTH; ++x) {
            float t = (x - CENTER_X) / SCALE;
            float inside = std::clamp(t, -1.0f, 1.0f);
            upper_[x] = upper_lid(inside, eye.open);
            lower_[x] = lower_lid(inside, eye.open);
            fold_[x] = corner_line(t) - 0.66f * std::max(0.0f, 1 - std::pow(std::fabs(t) / 1.25f, 2.4f)) + 0.03f;
        }

        sin_yaw_ = std::sin(eye.yaw);
        cos_yaw_ = std::cos(eye.yaw);
        sin_pitch_ = std::sin(eye.pitch);
        cos_pitch_ = std::cos(eye.pitch);

        // Роговица выпуклая, поэтому блик на ней сдвигается вслед за взглядом, но не так сильно.
        glint_x_ = sin_yaw_ * cos_pitch_ * BALL_RADIUS * 0.72f - 0.15f;
        glint_y_ = sin_pitch_ * BALL_RADIUS * 0.72f - 0.17f;
    }

    // ---------- Один пиксель ----------

    void draw_rows(const Eye& eye, int from, int to) {
        for (int y = from; y < to; ++y) {
            for (int x = 0; x < WIDTH; ++x) {
                pixels_[y * WIDTH + x] = pixel(eye, x, y);
            }
        }
    }

    Color pixel(const Eye& eye, int px, int py) const {
        float x = (px - CENTER_X) / SCALE;
        float y = (py - CENTER_Y) / SCALE;
        float above = (upper_[px] - y) * SCALE; // расстояние до век в пикселях
        float below = (y - lower_[px]) * SCALE;
        float outside = std::max(above, below);

        // На границе шириной в пиксель смешиваем кожу и глаз, чтобы не было лесенки.
        float cover = clamp01(0.5f - outside);
        Color result;
        if (cover > 0) {
            result = result + eyeball(eye, x, y, px) * cover;
        }
        if (cover < 1) {
            Color around = ascii_ ? dark_skin(eye, x, y, px) : skin(eye, x, y, px, py);
            result = result + around * (1 - cover);
        }
        return result;
    }

    Color eyeball(const Eye& eye, float x, float y, int px) const {
        // Находим точку на шаре под этим пикселем.
        float nx = x / BALL_RADIUS;
        float ny = y / BALL_RADIUS;
        float nz = std::sqrt(std::max(0.0f, 1 - nx * nx - ny * ny));

        // Поворачиваем её обратно, чтобы узнать, какая часть глаза сюда попала.
        float side = nx * cos_yaw_ - nz * sin_yaw_;
        float depth = nx * sin_yaw_ + nz * cos_yaw_;
        float up = ny * cos_pitch_ - depth * sin_pitch_;
        float front = ny * sin_pitch_ + depth * cos_pitch_;
        float distance = std::sqrt(side * side + up * up);

        Color color = sclera(eye, x, side, up, distance);
        if (front > 0 && distance < IRIS_RADIUS * 1.06f) {
            float border = smooth(IRIS_RADIUS * 1.06f, IRIS_RADIUS * 0.96f, distance);
            color = mix(color, iris(eye, side, up, distance), border);
        }

        // Объём: свет слева сверху, по краям шара темнее, под верхним веком тень.
        float light = 0.42f + 0.66f * std::max(0.0f, -0.35f * nx - 0.40f * ny + 0.85f * nz);
        light *= 0.28f + 0.72f * smooth(0.0f, 0.24f, y - upper_[px]);
        light *= 0.62f + 0.38f * smooth(0.0f, 0.10f, lower_[px] - y);
        light *= 0.45f + 0.55f * smooth(1.0f, 0.72f, std::fabs(x));
        color = color * light;

        return color + highlights(eye, x, y, px);
    }

    Color sclera(const Eye& eye, float x, float side, float up, float distance) const {
        float redness = ascii_ ? std::max(0.55f, eye.irritation) : eye.irritation;
        Color white = ascii_ ? Color{0.86f, 0.56f, 0.50f} : Color{0.93f, 0.89f, 0.85f};
        white = mix(white, {0.93f, 0.62f, 0.56f}, smooth(0.50f, 1.05f, std::fabs(x)) * 0.65f);
        white = mix(white, {0.85f, 0.34f, 0.28f}, redness * 0.38f);
        white = mix(white, {0.30f, 0.03f, 0.03f}, eye.demon * 0.62f);
        float vein = textures_.vein(side, up) * (ascii_ ? 1.8f : 0.42f + 0.58f * redness);
        Color color = mix(white, {0.62f, 0.05f, 0.05f}, clamp01(vein));

        // Розовый слёзный мешочек в уголке у носа.
        float corner = std::hypot((x + 0.95f) / 0.13f, (up - 0.03f) / 0.16f);
        color = mix(color, {0.78f, 0.36f, 0.33f}, smooth(1.1f, 0.4f, corner));
        return color * (0.80f + 0.20f * smooth(IRIS_RADIUS, IRIS_RADIUS + 0.10f, distance));
    }

    Color iris(const Eye& eye, float side, float up, float distance) const {
        float angle = std::atan2(up, side) / (2 * PI) + 0.5f;
        float radius = distance / IRIS_RADIUS;

        // У демона зрачок сжимается по горизонтали и превращается в щель.
        float slit = 1 + eye.demon * 3.2f;
        float stretched = std::sqrt(side * side * slit * slit + up * up * (1 - 0.45f * eye.demon)) / IRIS_RADIUS;
        float pupil_edge = eye.pupil * radius / std::max(0.001f, stretched);
        float ring = (radius - pupil_edge) / std::max(0.05f, 1 - pupil_edge);

        float fibers = textures_.iris(angle, ring);
        Color color = mix(colors_.dark, colors_.light, clamp01(fibers));
        color = mix(color, colors_.center * (0.35f + fibers * 0.8f), smooth(0.50f, 0.10f, ring) * 0.75f);
        color = color * (1 - 0.82f * smooth(0.74f, 1.0f, ring)); // тёмный ободок по краю

        // Свет проходит через роговицу и ярче освещает сторону напротив лампы.
        color = color * (0.80f + 0.75f * clamp01((side + up) / IRIS_RADIUS * 0.6f + 0.25f));
        color = color + colors_.light * (eye.demon * 0.35f * smooth(0.7f, 0.0f, ring));

        float pupil = smooth(eye.pupil + 0.035f, eye.pupil - 0.025f, stretched);
        return mix(color, {0.008f, 0.006f, 0.008f}, pupil);
    }

    Color highlights(const Eye& eye, float x, float y, int px) const {
        // Главный блик похож на окно с рамой.
        float dx = x - glint_x_;
        float dy = y - glint_y_ + dx * 0.15f;
        float window = smooth(0.078f, 0.062f, std::fabs(dx)) * smooth(0.098f, 0.080f, std::fabs(dy));
        window *= smooth(0.004f, 0.010f, std::fabs(dx)) * smooth(0.004f, 0.010f, std::fabs(dy + 0.01f));
        float power = window * 0.88f;

        float far_x = x - glint_x_ - 0.33f;
        float far_y = y - glint_y_ - 0.36f;
        power += 0.20f * std::exp(-(far_x * far_x + far_y * far_y) / 0.0022f);

        // Влажная полоска слезы вдоль нижнего века.
        float tear = (lower_[px] - y - 0.016f) / 0.007f;
        power += (0.40f + 0.3f * eye.irritation) * std::exp(-tear * tear) * noise(x * 14, 3) * smooth(1.0f, 0.8f, std::fabs(x));

        power *= smooth(0.0f, 0.03f, y - upper_[px]);
        return {power, power * 0.98f, power * 0.95f};
    }

    Color skin(const Eye& eye, float x, float y, int px, int py) const {
        float above = upper_[px] - y;
        float below = y - lower_[px];
        float edge = std::max(above, below);
        float beyond = std::max(0.0f, std::fabs(x) - 1); // за уголком глаза века уже нет
        edge = std::hypot(std::max(0.0f, edge), beyond);

        Color color = mix({0.66f, 0.47f, 0.40f}, {0.50f, 0.42f, 0.42f}, eye.demon);
        float light = textures_.skin(px, py);

        // Верхнее веко выпуклое, над ним глубокая складка.
        float fold = y - fold_[px];
        float lid = clamp01(above / std::max(0.05f, upper_[px] - fold_[px]));
        float top = fold > 0 ? 0.62f + 0.48f * std::sin(lid * PI) : 1.0f;
        top *= 1 - 0.62f * std::exp(-fold * fold / 0.0009f) * smooth(1.2f, 0.7f, std::fabs(x));
        top *= 0.72f + 0.28f * smooth(0.0f, 0.25f, std::fabs(fold));

        // Под глазом мешок и морщина.
        float bag = below - 0.20f + 0.10f * x * x;
        float bottom = 1 - 0.34f * std::exp(-bag * bag / 0.0016f) * smooth(1.2f, 0.5f, std::fabs(x));
        float wrinkle = below - 0.10f + 0.05f * x * x;
        bottom *= 1 - 0.18f * std::exp(-wrinkle * wrinkle / 0.0002f);

        light *= mix(bottom, top, smooth(-0.12f, 0.12f, above - below));

        // Возле глаза кожа краснее, а сам край века влажный и розовый.
        color = mix(color, {0.55f, 0.20f, 0.18f}, smooth(0.26f, 0.0f, edge) * (0.35f + 0.45f * eye.irritation));
        float rim = smooth(0.034f, 0.022f, edge);
        color = mix(color, {0.80f, 0.46f, 0.42f}, rim * 0.8f);
        light = mix(light, 0.85f, rim * 0.6f);

        // К краям картинки всё уходит в темноту.
        float shade = std::exp(-(x * x * 0.62f + y * y * 1.55f));
        return color * (light * (0.05f + 1.05f * shade));
    }

    // Фон для режима символов: чёрный, светятся только край века и складка над ним.
    Color dark_skin(const Eye& eye, float x, float y, int px) const {
        float above = upper_[px] - y;
        float below = y - lower_[px];
        float edge = std::hypot(std::max(0.0f, std::max(above, below)), std::max(0.0f, std::fabs(x) - 1));
        float glow = 0.75f * std::exp(-edge / 0.022f) + 0.07f * std::exp(-edge / 0.12f);
        float fold = y - fold_[px];
        if (above > 0) {
            glow += 0.26f * std::exp(-fold * fold / 0.0005f) * smooth(1.15f, 0.6f, std::fabs(x));
        }
        glow *= 1 + 0.5f * eye.demon;
        return {glow, glow * 0.10f, glow * 0.08f};
    }

    // ---------- Ресницы и кровь ----------

    void make_lashes() {
        Random random;
        for (int i = 0; i < 130; ++i) {
            float t = -0.86f + 1.82f * i / 129 + random.range(-0.012f, 0.012f);
            float length = (0.17f + 0.13f * clamp01(t + 0.7f)) * random.range(0.7f, 1.15f);
            lashes_.push_back({std::min(t, 0.985f), length, random.range(-0.16f, 0.16f), true});
        }
        for (int i = 0; i < 70; ++i) {
            float t = -0.70f + 1.62f * i / 69 + random.range(-0.015f, 0.015f);
            lashes_.push_back({t, random.range(0.06f, 0.12f), random.range(-0.25f, 0.25f), false});
        }
    }

    // Мягкая круглая точка. Из цепочки таких точек получаются ресницы и капли.
    void dot(float cx, float cy, float radius, const Color& color, float alpha) {
        int from_x = std::max(0, static_cast<int>(cx - radius - 1));
        int to_x = std::min(WIDTH - 1, static_cast<int>(cx + radius + 1));
        int from_y = std::max(0, static_cast<int>(cy - radius - 1));
        int to_y = std::min(HEIGHT - 1, static_cast<int>(cy + radius + 1));
        for (int y = from_y; y <= to_y; ++y) {
            for (int x = from_x; x <= to_x; ++x) {
                float cover = clamp01(radius + 0.5f - std::hypot(x - cx, y - cy)) * alpha;
                Color& pixel = pixels_[y * WIDTH + x];
                pixel = mix(pixel, color, cover);
            }
        }
    }

    void draw_lashes(const Eye& eye) {
        Color color = ascii_ ? Color{0.62f, 0.07f, 0.06f} : Color{0.02f, 0.015f, 0.015f};
        // Символы крупные, поэтому для них ресницы реже, длиннее и толще.
        std::size_t step = ascii_ ? 5 : 1;
        float thickness = ascii_ ? 2.2f : 1.0f;
        for (std::size_t n = 0; n < lashes_.size(); n += step) {
            Lash lash = lashes_[n];
            lash.length *= ascii_ ? 1.35f : 1.0f;
            float t = lash.position;
            float root_y = lash.upper ? upper_lid(t, eye.open) - 0.012f : lower_lid(t, eye.open) + 0.022f;
            float angle = t * 0.95f + lash.tilt;

            // Когда глаз закрывается, верхние ресницы опускаются вместе с веком.
            float direction = lash.upper ? mix(0.75f, -1.0f, clamp01(eye.open * 1.3f)) : 0.9f;
            float end_x = t + std::sin(angle) * lash.length;
            float end_y = root_y + std::cos(angle) * lash.length * direction;
            float middle_x = t + std::sin(angle) * lash.length * 0.55f;
            float middle_y = root_y + (lash.upper ? 0.10f : 0.25f) * lash.length;

            constexpr int STEPS = 40;
            for (int i = 0; i <= STEPS; ++i) {
                // Кривая Безье: плавная дуга через три точки.
                float k = static_cast<float>(i) / STEPS;
                float a = (1 - k) * (1 - k);
                float b = 2 * k * (1 - k);
                float c = k * k;
                float x = a * t + b * middle_x + c * end_x;
                float y = a * root_y + b * middle_y + c * end_y;
                float radius = (lash.upper ? 1.7f : 1.0f) * thickness * (1 - k * 0.85f);
                dot(CENTER_X + x * SCALE, CENTER_Y + y * SCALE, radius, color, 0.75f);
            }
        }
    }

    void draw_blood(const Eye& eye) {
        const float positions[] = {-0.52f, -0.14f, 0.21f, 0.58f};
        Color dark = ascii_ ? Color{0.75f, 0.02f, 0.02f} : Color{0.27f, 0.0f, 0.01f};
        const float lengths[] = {0.34f, 0.52f, 0.28f, 0.44f};
        for (int i = 0; i < 4; ++i) {
            float start = lower_lid(positions[i], eye.open);
            float length = lengths[i] * eye.blood;
            int steps = static_cast<int>(length * SCALE);
            for (int step = 0; step <= steps; ++step) {
                float y = CENTER_Y + start * SCALE + step;
                float wobble = (noise(step * 0.03f, i * 10.0f) - 0.5f) * 22 * smooth(0, 60, static_cast<float>(step));
                float x = CENTER_X + positions[i] * SCALE + wobble;
                float drop = smooth(14, 0, static_cast<float>(steps - step)); // на конце капля толще
                float radius = 2.6f + 2.4f * drop;
                dot(x, y, radius, dark, 0.55f);
                dot(x - 1, y, radius * 0.3f, {0.72f, 0.10f, 0.08f}, 0.30f);
            }
        }
    }
};

// ===================== Превращение картинки в символы =====================

class AsciiFilter {
public:
    AsciiFilter() {
        make_glyphs();
        // Сортируем символы по количеству закрашенных точек: от пробела до самых жирных.
        std::sort(glyphs_.begin(), glyphs_.end(), [](const Glyph& a, const Glyph& b) { return a.ink < b.ink; });
    }

    void convert(const Painter& painter, float time, std::uint32_t* target) const {
        for (int row = 0; row < ROWS; ++row) {
            for (int column = 0; column < COLUMNS; ++column) {
                draw_cell(cell_color(painter, column, row), column, row, time, target);
            }
        }
    }

private:
    struct Glyph {
        std::vector<float> dots; // насколько закрашена каждая точка символа
        float ink = 0;           // сумма всех точек
    };
    std::vector<Glyph> glyphs_;

    // Просим Windows нарисовать каждый символ в памяти и запоминаем его точки.
    void make_glyphs() {
        const std::string symbols = " .'-:;~=+*!icvoxsXYOZ0#%&8B@$";
        BITMAPINFO info = {};
        info.bmiHeader.biSize = sizeof(info.bmiHeader);
        info.bmiHeader.biWidth = GLYPH_WIDTH;
        info.bmiHeader.biHeight = -GLYPH_HEIGHT;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;

        void* memory = nullptr;
        HDC context = CreateCompatibleDC(nullptr);
        HBITMAP bitmap = CreateDIBSection(context, &info, DIB_RGB_COLORS, &memory, nullptr, 0);
        HFONT font = CreateFontW(-14, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                 CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, FIXED_PITCH, L"Consolas");
        HGDIOBJ old_bitmap = SelectObject(context, bitmap);
        HGDIOBJ old_font = SelectObject(context, font);
        SetTextColor(context, RGB(255, 255, 255));
        SetBkColor(context, RGB(0, 0, 0));

        for (char symbol : symbols) {
            RECT area = {0, 0, GLYPH_WIDTH, GLYPH_HEIGHT};
            ExtTextOutA(context, 0, -1, ETO_OPAQUE, &area, &symbol, 1, nullptr);
            GdiFlush();
            const auto* points = static_cast<const std::uint32_t*>(memory);
            Glyph glyph;
            for (int i = 0; i < GLYPH_WIDTH * GLYPH_HEIGHT; ++i) {
                float dot = (points[i] & 0xFF) / 255.0f;
                glyph.dots.push_back(dot);
                glyph.ink += dot;
            }
            glyphs_.push_back(glyph);
        }
        SelectObject(context, old_font);
        SelectObject(context, old_bitmap);
        DeleteObject(font);
        DeleteObject(bitmap);
        DeleteDC(context);
    }

    // Средний цвет куска картинки, который заменит один символ.
    static Color cell_color(const Painter& painter, int column, int row) {
        Color sum;
        for (int y = 0; y < CELL_HEIGHT; ++y) {
            for (int x = 0; x < CELL_WIDTH; ++x) {
                sum = sum + painter.at(column * CELL_WIDTH + x, row * CELL_HEIGHT + y);
            }
        }
        return sum * (1.0f / (CELL_WIDTH * CELL_HEIGHT));
    }

    void draw_cell(const Color& color, int column, int row, float time, std::uint32_t* target) const {
        float brightness = clamp01(std::max({color.r, color.g, color.b}));

        // Чем ярче место, тем жирнее символ. Часть символов иногда меняется, и глаз "мерцает".
        int last = static_cast<int>(glyphs_.size()) - 1;
        int index = static_cast<int>(std::pow(brightness, 0.75f) * last + 0.5f);
        int moment = static_cast<int>(time * 7 + hash(column, row) * 50);
        if (index > 2 && hash(column + moment * 131, row) < 0.22f) {
            index += hash(column, row + moment * 57) < 0.5f ? -2 : 2;
        }
        const Glyph& glyph = glyphs_[std::clamp(index, 0, last)];

        // Делаем символ ярче, чем исходное место: сам он закрашивает только часть клетки.
        float boost = brightness > 0.001f ? std::pow(brightness, 0.55f) / brightness : 0.0f;
        Color bright = color * boost;
        for (int y = 0; y < GLYPH_HEIGHT; ++y) {
            std::uint32_t* line = target + (row * GLYPH_HEIGHT + y) * ASCII_WIDTH + column * GLYPH_WIDTH;
            for (int x = 0; x < GLYPH_WIDTH; ++x) {
                line[x] = to_pixel(bright * glyph.dots[y * GLYPH_WIDTH + x] + color * 0.22f);
            }
        }
    }
};

// ===================== Пульт управления в консоли =====================

class Console {
public:
    Console() {
        SetConsoleOutputCP(CP_UTF8);
        SetConsoleTitleW(L"Пульт глаза");
        // Выключаем выделение мышкой: пока текст выделен, консоль останавливает программу.
        SetConsoleMode(GetStdHandle(STD_INPUT_HANDLE), ENABLE_EXTENDED_FLAGS);
    }

    void show_menu() const {
        std::cout << "\n  ГЛАЗ ЗАПУЩЕН. Нажимайте клавиши прямо здесь:\n\n"
                  << "    W      поставить на обои / вернуть в окно\n"
                  << "    A      символы / реализм\n"
                  << "    1-5    цвет: красный, голубой, зелёный, карий, серый\n"
                  << "    D      демон / успокоить\n"
                  << "    P      ткнуть в глаз\n"
                  << "    F      весь экран\n"
                  << "    Esc    выход\n\n";
    }

    // Печатает состояние поверх старой строки и только когда оно изменилось.
    void show_status(const std::string& status) {
        if (status != last_status_) {
            std::cout << "\r  Сейчас: " << status << "                    " << std::flush;
            last_status_ = status;
        }
    }

    // Возвращает код клавиши или 0. Код не зависит от раскладки: русская Ц и W - одна клавиша.
    static WPARAM read_key() {
        HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
        DWORD count = 0;
        while (GetNumberOfConsoleInputEvents(input, &count) && count > 0) {
            INPUT_RECORD record;
            if (!ReadConsoleInputW(input, &record, 1, &count)) {
                return 0;
            }
            if (record.EventType == KEY_EVENT && record.Event.KeyEvent.bKeyDown) {
                return record.Event.KeyEvent.wVirtualKeyCode;
            }
        }
        return 0;
    }

private:
    std::string last_status_;
};

// ===================== Окно =====================


class Window {
public:
    bool create() {
        SetProcessDPIAware();
        WNDCLASSW description = {};
        description.lpfnWndProc = handle_message;
        description.hInstance = GetModuleHandleW(nullptr);
        description.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)); // обычная стрелка
        description.lpszClassName = L"EyeWindow";
        RegisterClassW(&description);

        RECT size = {0, 0, WIDTH * 5 / 4, HEIGHT * 5 / 4};
        AdjustWindowRect(&size, WS_OVERLAPPEDWINDOW, FALSE);
        handle_ = CreateWindowExW(0, L"EyeWindow", L"Я тебя вижу   |   A стиль, 1-5 цвет, D демон, F весь экран, W обои, Esc выход",
                                  WS_OVERLAPPEDWINDOW | WS_VISIBLE, CW_USEDEFAULT, CW_USEDEFAULT,
                                  size.right - size.left, size.bottom - size.top, nullptr, nullptr,
                                  description.hInstance, nullptr);
        if (handle_ == nullptr) {
            return false;
        }
        SetWindowLongPtrW(handle_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
        return true;
    }

    void stop() { running_ = false; }

    void run() {
        using Clock = std::chrono::steady_clock;
        auto previous = Clock::now();
        GetCursorPos(&last_cursor_);
        console_.show_menu();

        while (running_) {
            while (WPARAM key = console_.read_key()) {
                press_key(key);
            }
            console_.show_status(status());
            MSG message;
            while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }
            auto now = Clock::now();
            float dt = std::chrono::duration<float>(now - previous).count();
            if (dt < (wallpaper_ ? WALLPAPER_FRAME : WINDOW_FRAME)) {
                Sleep(1); // рано рисовать следующий кадр
                continue;
            }
            previous = now;
            if (!IsIconic(handle_) && !(wallpaper_ && desktop_hidden())) {
                update(std::min(dt, 0.1f));
                show();
            }
        }
        if (wallpaper_) {
            leave_wallpaper();
        }
    }

private:
    HWND handle_ = nullptr;
    std::atomic<bool> running_ = true; // atomic: меняется ещё и из потока, который следит за консолью
    bool wallpaper_ = false;
    bool was_pressed_ = false;
    bool fullscreen_ = false;
    WINDOWPLACEMENT old_place_ = {};
    POINT last_cursor_ = {};
    int color_index_ = 0;
    Eye eye_;
    Painter painter_;
    AsciiFilter filter_;
    Console console_;
    bool ascii_ = true;
    float time_ = 0;
    std::vector<std::uint32_t> screen_ = std::vector<std::uint32_t>(ASCII_WIDTH * ASCII_HEIGHT);

    std::string status() const {
        const char* moods[] = {"спокоен", "испуган", "засыпает", "спит", "ДЕМОН"}; // порядок как в enum Mood
        std::string place = wallpaper_ ? "на обоях" : fullscreen_ ? "весь экран" : "в окне";
        return place + ", " + (ascii_ ? "символы" : "реализм") + ", цвет " + std::to_string(color_index_ + 1) + ", " +
               moods[eye_.mood()];
    }

    void update(float dt) {
        RECT client;
        GetClientRect(handle_, &client);
        POINT center = {client.right / 2, client.bottom / 2};
        ClientToScreen(handle_, &center);
        POINT cursor = last_cursor_;
        GetCursorPos(&cursor); // работает, даже если курсор за пределами окна

        float screen_width = static_cast<float>(GetSystemMetrics(SM_CXSCREEN));
        float reach = screen_width * 0.30f;
        // atan: чем дальше курсор, тем слабее он доворачивает глаз.
        float look_x = std::atan((cursor.x - center.x) / reach) / (PI / 2) * 1.35f;
        float look_y = std::atan((cursor.y - center.y) / reach) / (PI / 2) * 1.35f;
        float moved = std::hypot(static_cast<float>(cursor.x - last_cursor_.x), static_cast<float>(cursor.y - last_cursor_.y));
        last_cursor_ = cursor;

        eye_.update(dt, std::clamp(look_x, -1.0f, 1.0f), std::clamp(look_y, -1.0f, 1.0f), moved / screen_width / dt);
        if (wallpaper_) {
            check_desktop_click(cursor);
        }
        time_ += dt;
        painter_.draw(eye_, color_index_, ascii_);
        if (ascii_) {
            filter_.convert(painter_, time_, screen_.data());
        } else {
            painter_.export_to(screen_.data());
        }
    }

    // Растягивает картинку на всё окно, сохраняя пропорции. Лишнее обрезается по краям.
    void show() {
        RECT client;
        GetClientRect(handle_, &client);
        float zoom = std::max(client.right / static_cast<float>(WIDTH), client.bottom / static_cast<float>(HEIGHT));
        int width = static_cast<int>(WIDTH * zoom);
        int height = static_cast<int>(HEIGHT * zoom);

        int source_width = ascii_ ? ASCII_WIDTH : WIDTH;
        int source_height = ascii_ ? ASCII_HEIGHT : HEIGHT;
        BITMAPINFO info = {};
        info.bmiHeader.biSize = sizeof(info.bmiHeader);
        info.bmiHeader.biWidth = source_width;
        info.bmiHeader.biHeight = -source_height; // минус: первая строка сверху
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;

        HDC context = GetDC(handle_);
        SetStretchBltMode(context, HALFTONE);
        StretchDIBits(context, (client.right - width) / 2, (client.bottom - height) / 2, width, height, 0, 0,
                      source_width, source_height, screen_.data(), &info, DIB_RGB_COLORS, SRCCOPY);
        ReleaseDC(handle_, context);
    }

    void toggle_fullscreen() {
        fullscreen_ = !fullscreen_;
        if (fullscreen_) {
            old_place_.length = sizeof(old_place_);
            GetWindowPlacement(handle_, &old_place_);
            MONITORINFO monitor = {};
            monitor.cbSize = sizeof(monitor);
            GetMonitorInfoW(MonitorFromWindow(handle_, MONITOR_DEFAULTTONEAREST), &monitor);
            const RECT& area = monitor.rcMonitor;
            SetWindowLongPtrW(handle_, GWL_STYLE, WS_POPUP | WS_VISIBLE);
            SetWindowPos(handle_, HWND_TOP, area.left, area.top, area.right - area.left, area.bottom - area.top,
                         SWP_FRAMECHANGED);
        } else {
            SetWindowLongPtrW(handle_, GWL_STYLE, WS_OVERLAPPEDWINDOW | WS_VISIBLE);
            SetWindowPlacement(handle_, &old_place_);
            SetWindowPos(handle_, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
        }
    }

    // ---------- Живые обои ----------

    // Окно становится частью рабочего стола и прячется позади иконок.
    void enter_wallpaper() {
        HWND desktop = FindWindowW(L"Progman", nullptr);
        if (wallpaper_ || desktop == nullptr) {
            return;
        }
        // Запасной способ вернуть глаз в окно, если консоль свёрнута.
        RegisterHotKey(handle_, WALLPAPER_HOTKEY, MOD_CONTROL | MOD_ALT, 'W');
        if (fullscreen_) {
            toggle_fullscreen();
        }
        old_place_.length = sizeof(old_place_);
        GetWindowPlacement(handle_, &old_place_);

        // Это сообщение просит Windows отделить слой обоев от слоя иконок.
        SendMessageTimeoutW(desktop, 0x052C, 0xD, 1, SMTO_NORMAL, 1000, nullptr);
        HWND parent = desktop;
        HWND icons = FindWindowExW(desktop, nullptr, L"SHELLDLL_DefView", nullptr);
        if (icons == nullptr) {
            // В старых версиях Windows слой обоев - отдельное окно сразу после окна с иконками.
            HWND worker = nullptr;
            while ((worker = FindWindowExW(nullptr, worker, L"WorkerW", nullptr)) != nullptr) {
                if (FindWindowExW(worker, nullptr, L"SHELLDLL_DefView", nullptr) != nullptr) {
                    parent = FindWindowExW(nullptr, worker, L"WorkerW", nullptr);
                    break;
                }
            }
        }

        SetWindowLongPtrW(handle_, GWL_STYLE, WS_CHILD | WS_VISIBLE);
        SetWindowLongPtrW(handle_, GWL_EXSTYLE, WS_EX_LAYERED);
        SetLayeredWindowAttributes(handle_, 0, 255, LWA_ALPHA);
        SetParent(handle_, parent);
        POINT corner = {0, 0};
        ScreenToClient(parent, &corner);
        SetWindowPos(handle_, icons != nullptr ? icons : HWND_TOP, corner.x, corner.y, GetSystemMetrics(SM_CXSCREEN),
                     GetSystemMetrics(SM_CYSCREEN), SWP_FRAMECHANGED | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        wallpaper_ = true;
    }

    void leave_wallpaper() {
        UnregisterHotKey(handle_, WALLPAPER_HOTKEY);
        wallpaper_ = false;
        SetParent(handle_, nullptr);
        SetWindowLongPtrW(handle_, GWL_EXSTYLE, 0);
        SetWindowLongPtrW(handle_, GWL_STYLE, WS_OVERLAPPEDWINDOW | WS_VISIBLE);
        SetWindowPlacement(handle_, &old_place_);
        SetWindowPos(handle_, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_FRAMECHANGED);
        SetForegroundWindow(handle_);
        SystemParametersInfoW(SPI_SETDESKWALLPAPER, 0, nullptr, 0); // просим Windows перерисовать обычные обои
    }

    static bool is_desktop(HWND window) {
        wchar_t name[32] = {};
        GetClassNameW(GetAncestor(window, GA_ROOT), name, 32);
        return std::wstring(name) == L"Progman" || std::wstring(name) == L"WorkerW";
    }

    // Если поверх развёрнуто другое окно, обоев не видно и рисовать их незачем.
    static bool desktop_hidden() {
        HWND active = GetForegroundWindow();
        return active != nullptr && !is_desktop(active) && IsZoomed(active);
    }

    // Щелчки по рабочему столу достаются иконкам, поэтому состояние кнопки проверяем сами.
    void check_desktop_click(POINT cursor) {
        bool pressed = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
        if (pressed && !was_pressed_ && is_desktop(WindowFromPoint(cursor))) {
            eye_.poke();
        }
        was_pressed_ = pressed;
    }

    void press_key(WPARAM key) {
        switch (key) {
            case '1':
            case '2':
            case '3':
            case '4':
            case '5':       color_index_ = static_cast<int>(key - '1'); break;
            case 'A':       ascii_ = !ascii_; break;
            case 'D':       eye_.toggle_demon(); break;
            case 'P':       eye_.poke(); break;
            case 'F':
                if (!wallpaper_) {
                    toggle_fullscreen();
                }
                break;
            case 'W':       wallpaper_ ? leave_wallpaper() : enter_wallpaper(); break;
            case VK_ESCAPE: running_ = false; break;
        }
    }

    // Windows вызывает эту функцию при каждом событии окна.
    static LRESULT CALLBACK handle_message(HWND handle, UINT message, WPARAM wparam, LPARAM lparam) {
        auto* window = reinterpret_cast<Window*>(GetWindowLongPtrW(handle, GWLP_USERDATA));
        if (window != nullptr) {
            switch (message) {
                case WM_KEYDOWN:     window->press_key(wparam); return 0;
                case WM_LBUTTONDOWN: window->eye_.poke(); return 0;
                case WM_HOTKEY:      window->leave_wallpaper(); return 0;
                case WM_DESTROY:     window->running_ = false; return 0;
                case WM_ERASEBKGND:  return 1; // фон не стираем, иначе картинка мигает
                case WM_CLOSE:       window->running_ = false; return 0;
            }
        }
        return DefWindowProcW(handle, message, wparam, lparam);
    }
};

static Window window;

// Вызывается, когда консоль закрывают крестиком: даём глазу убрать себя с обоев.
BOOL WINAPI handle_console_close(DWORD) {
    window.stop();
    Sleep(2000);
    return TRUE;
}

int main() {
    SetConsoleCtrlHandler(handle_console_close, TRUE);
    if (!window.create()) {
        return 1;
    }
    window.run();
    return 0;
}
