/*
 * Трекер расходов и доходов (бюджет).
 *
 * Консольное приложение на C++. Хранит список операций
 * (доход/расход) в памяти, умеет считать итоги по категориям,
 * ставить лимиты бюджета по категориям и сохранять/загружать
 * данные из текстового файла, чтобы они не терялись между
 * запусками программы.
 *
 * Сборка:   g++ -std=c++20 main.cpp -o budget_tracker
 * Запуск:   ./budget_tracker
 */

#include <algorithm>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

/* ------------------------------------------------------------- */
/* Константы и типы данных                                       */
/* ------------------------------------------------------------- */

const std::string DATA_FILE = "budget.txt";

enum TransactionType {
    INCOME = 0,
    EXPENSE = 1
};

struct Transaction {
    int id;
    std::string date;
    TransactionType type;
    std::string category;
    std::string description;
    double amount; // всегда хранится как положительное число
};

struct BudgetLimit {
    std::string category;
    double limit;
};

/* ------------------------------------------------------------- */
/* Глобальное состояние программы                                */
/*                                                                */
/* Чтобы не таскать ссылки через каждую функцию, весь список      */
/* операций и лимитов хранится в двух простых глобальных векторах.*/
/* ------------------------------------------------------------- */

static std::vector<Transaction> transactions;
static int next_id = 1;

static std::vector<BudgetLimit> limits;

/* ------------------------------------------------------------- */
/* Вспомогательные функции ввода                                 */
/* ------------------------------------------------------------- */

/* Печатает приглашение и читает одну строку целиком. std::string сам
   растёт под любую длину ввода, поэтому здесь нет классической для C
   проблемы с переполнением фиксированного буфера. */
static std::string read_line(const std::string &prompt) {
    std::string line;
    std::cout << prompt;
    std::getline(std::cin, line);
    return line;
}

static int read_int(const std::string &prompt) {
    std::string line = read_line(prompt);
    try {
        return std::stoi(line);
    } catch (...) {
        return 0; // если ввели не число — считаем, что ввели 0
    }
}

static double read_double(const std::string &prompt) {
    std::string line = read_line(prompt);
    try {
        return std::stod(line);
    } catch (...) {
        return 0.0;
    }
}

/* Печатает "Доход" или "Расход" по типу операции. */
static const char *type_name(TransactionType type) {
    return type == INCOME ? "Доход" : "Расход";
}

/* ------------------------------------------------------------- */
/* Работа с лимитами бюджета                                     */
/* ------------------------------------------------------------- */

/* Ищет лимит для категории. Возвращает итератор на найденный лимит
   или limits.end(), если лимит для такой категории не задан. */
static std::vector<BudgetLimit>::iterator find_limit(const std::string &category) {
    return std::find_if(limits.begin(), limits.end(), [&](const BudgetLimit &l) {
        return l.category == category;
    });
}

static void set_budget_limit() {
    std::string category = read_line("Категория: ");
    double amount = read_double("Лимит расходов на месяц/период: ");

    auto it = find_limit(category);
    if (it == limits.end()) {
        limits.push_back({category, amount});
    } else {
        it->limit = amount;
    }

    std::cout << "Лимит для категории \"" << category << "\" установлен: " << amount << "\n";
}

/* Считает сумму всех расходов по категории. */
static double sum_expenses_in_category(const std::string &category) {
    double total = 0.0;
    for (const Transaction &t : transactions) {
        if (t.type == EXPENSE && t.category == category) {
            total += t.amount;
        }
    }
    return total;
}

/* Проверяет лимит по категории и выводит предупреждение при превышении. */
static void check_budget_limit(const std::string &category) {
    auto it = find_limit(category);
    if (it == limits.end()) {
        return; // для этой категории лимит не задан
    }

    double spent = sum_expenses_in_category(category);
    if (spent > it->limit) {
        std::cout << "ВНИМАНИЕ: превышен лимит по категории \"" << category << "\"! "
                   << "Потрачено " << spent << " из " << it->limit << "\n";
    }
}

/* ------------------------------------------------------------- */
/* Добавление, удаление и поиск операций                         */
/* ------------------------------------------------------------- */

static void add_transaction() {
    Transaction t;
    t.id = next_id;

    t.date = read_line("Дата (ГГГГ-ММ-ДД): ");

    int type_choice = read_int("Тип (0 - доход, 1 - расход): ");
    t.type = (type_choice == 0) ? INCOME : EXPENSE;

    t.category = read_line("Категория: ");
    t.description = read_line("Описание: ");
    t.amount = read_double("Сумма: ");

    if (t.amount < 0) {
        t.amount = -t.amount; // сумма всегда хранится положительной
    }

    transactions.push_back(t);
    next_id++;

    std::cout << "Операция добавлена (id=" << t.id << ").\n";

    if (t.type == EXPENSE) {
        check_budget_limit(t.category);
    }
}

static void delete_transaction() {
    int id = read_int("Введите id операции для удаления: ");

    auto it = std::find_if(transactions.begin(), transactions.end(), [&](const Transaction &t) {
        return t.id == id;
    });

    if (it == transactions.end()) {
        std::cout << "Операция с id=" << id << " не найдена.\n";
        return;
    }

    transactions.erase(it);
    std::cout << "Операция с id=" << id << " удалена.\n";
}

/* ------------------------------------------------------------- */
/* Сортировка и вывод списков                                    */
/* ------------------------------------------------------------- */

static void sort_by_date() {
    std::sort(transactions.begin(), transactions.end(), [](const Transaction &a, const Transaction &b) {
        return a.date < b.date;
    });
}

/* Весь вывод в этом файле идёт только через std::cout — если
   подмешать сюда ещё и printf (поток C), буферы вывода C и C++
   не гарантированно синхронизируются друг с другом, и часть строк
   может выводиться не по порядку или теряться. */
static void print_header() {
    std::cout << std::left << std::setw(5) << "ID" << " " << std::setw(11) << "Дата" << " "
               << std::setw(8) << "Тип" << " " << std::setw(16) << "Категория" << " "
               << std::setw(26) << "Описание" << " " << std::right << std::setw(10) << "Сумма" << "\n";
}

static void print_transaction(const Transaction &t) {
    std::cout << std::left << std::setw(5) << t.id << " " << std::setw(11) << t.date << " "
               << std::setw(8) << type_name(t.type) << " " << std::setw(16) << t.category << " "
               << std::setw(26) << t.description << " " << std::right << std::setw(10) << t.amount << "\n";
}

static void print_all() {
    if (transactions.empty()) {
        std::cout << "Список операций пуст.\n";
        return;
    }

    sort_by_date();

    print_header();
    for (const Transaction &t : transactions) {
        print_transaction(t);
    }
}

static void print_by_category() {
    std::string category = read_line("Категория: ");
    bool found = false;

    print_header();
    for (const Transaction &t : transactions) {
        if (t.category == category) {
            print_transaction(t);
            found = true;
        }
    }

    if (!found) {
        std::cout << "По категории \"" << category << "\" операций не найдено.\n";
    }
}

/* Печатает общие итоги: сумма доходов, сумма расходов, баланс. */
static void print_summary() {
    double income_total = 0.0;
    double expense_total = 0.0;

    for (const Transaction &t : transactions) {
        if (t.type == INCOME) {
            income_total += t.amount;
        } else {
            expense_total += t.amount;
        }
    }

    std::cout << "Доходы:  " << income_total << "\n";
    std::cout << "Расходы: " << expense_total << "\n";
    std::cout << "Баланс:  " << (income_total - expense_total) << "\n";
}

/* Итоги по каждой категории: std::map сам группирует и сортирует
   категории по названию, поэтому отдельный "список уже увиденных
   категорий", как пришлось бы в C, тут не нужен. */
static void print_summary_by_category() {
    if (transactions.empty()) {
        std::cout << "Список операций пуст.\n";
        return;
    }

    std::map<std::string, std::pair<double, double>> totals; // категория -> (доход, расход)

    for (const Transaction &t : transactions) {
        if (t.type == INCOME) {
            totals[t.category].first += t.amount;
        } else {
            totals[t.category].second += t.amount;
        }
    }

    std::cout << std::left << std::setw(16) << "Категория" << " " << std::right << std::setw(12) << "Доход"
               << " " << std::setw(12) << "Расход" << "\n";
    for (const auto &entry : totals) {
        std::cout << std::left << std::setw(16) << entry.first << " " << std::right
                   << std::setw(12) << entry.second.first << " " << std::setw(12) << entry.second.second << "\n";
    }
}

/* ------------------------------------------------------------- */
/* Сохранение и загрузка из файла                                 */
/*                                                                */
/* Формат файла — обычный текст, одна операция на строку, поля    */
/* разделены символом '|':                                        */
/*   id|дата|тип|категория|описание|сумма                         */
/* ------------------------------------------------------------- */

static void save_to_file() {
    std::ofstream file(DATA_FILE);
    if (!file.is_open()) {
        std::cout << "Не удалось открыть файл \"" << DATA_FILE << "\" для записи.\n";
        return;
    }

    for (const Transaction &t : transactions) {
        file << t.id << '|' << t.date << '|' << static_cast<int>(t.type) << '|'
             << t.category << '|' << t.description << '|' << t.amount << '\n';
    }

    std::cout << "Сохранено " << transactions.size() << " операций в файл \"" << DATA_FILE << "\".\n";
}

/* Разбирает одну строку файла на поля по символу '|' и заполняет
   структуру Transaction. Возвращает true при успехе. */
static bool parse_transaction_line(const std::string &line, Transaction &t) {
    std::stringstream ss(line);
    std::string field;

    if (!std::getline(ss, field, '|')) return false;
    t.id = std::stoi(field);

    if (!std::getline(ss, field, '|')) return false;
    t.date = field;

    if (!std::getline(ss, field, '|')) return false;
    t.type = (std::stoi(field) == 0) ? INCOME : EXPENSE;

    if (!std::getline(ss, field, '|')) return false;
    t.category = field;

    if (!std::getline(ss, field, '|')) return false;
    t.description = field;

    if (!std::getline(ss, field, '|')) return false;
    t.amount = std::stod(field);

    return true;
}

static void load_from_file() {
    std::ifstream file(DATA_FILE);
    if (!file.is_open()) {
        std::cout << "Файл \"" << DATA_FILE << "\" не найден.\n";
        return;
    }

    transactions.clear();
    next_id = 1;

    std::string line;
    int loaded = 0;
    while (std::getline(file, line)) {
        if (line.empty()) {
            continue; // пропускаем пустые строки
        }

        Transaction t;
        try {
            if (parse_transaction_line(line, t)) {
                transactions.push_back(t);
                loaded++;
                if (t.id >= next_id) {
                    next_id = t.id + 1;
                }
            }
        } catch (...) {
            // строка повреждена — просто пропускаем её
        }
    }

    std::cout << "Загружено " << loaded << " операций из файла \"" << DATA_FILE << "\".\n";
}

/* ------------------------------------------------------------- */
/* Меню и точка входа                                            */
/* ------------------------------------------------------------- */

static void print_menu() {
    std::cout << "\n=== Трекер расходов ===\n";
    std::cout << "1. Добавить операцию\n";
    std::cout << "2. Показать все операции\n";
    std::cout << "3. Показать операции по категории\n";
    std::cout << "4. Удалить операцию по id\n";
    std::cout << "5. Итоги: доходы / расходы / баланс\n";
    std::cout << "6. Итоги по категориям\n";
    std::cout << "7. Установить лимит бюджета для категории\n";
    std::cout << "8. Сохранить в файл\n";
    std::cout << "9. Загрузить из файла\n";
    std::cout << "0. Выход\n";
}

int main() {
    // Задаём формат чисел с плавающей точкой один раз на весь std::cout:
    // всегда 2 знака после запятой (а не "50000" вместо "50000.00").
    std::cout << std::fixed << std::setprecision(2);

    std::cout << "Добро пожаловать в трекер расходов!\n";

    bool running = true;
    while (running) {
        print_menu();
        int choice = read_int("Выберите пункт меню: ");

        switch (choice) {
            case 1:
                add_transaction();
                break;
            case 2:
                print_all();
                break;
            case 3:
                print_by_category();
                break;
            case 4:
                delete_transaction();
                break;
            case 5:
                print_summary();
                break;
            case 6:
                print_summary_by_category();
                break;
            case 7:
                set_budget_limit();
                break;
            case 8:
                save_to_file();
                break;
            case 9:
                load_from_file();
                break;
            case 0:
                running = false;
                std::cout << "До свидания!\n";
                break;
            default:
                std::cout << "Неизвестный пункт меню, попробуйте ещё раз.\n";
                break;
        }
    }

    return 0;
}
