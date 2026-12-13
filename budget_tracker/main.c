/*
 * Трекер расходов и доходов (бюджет).
 *
 * Консольное приложение на чистом C. Хранит список операций
 * (доход/расход) в оперативной памяти, умеет считать итоги по
 * категориям, ставить лимиты бюджета по категориям и сохранять/
 * загружать данные из текстового файла, чтобы они не терялись
 * между запусками программы.
 *
 * Сборка:   gcc main.c -o budget_tracker
 * Запуск:   ./budget_tracker
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------- */
/* Константы и типы данных                                       */
/* ------------------------------------------------------------- */

#define MAX_TRANSACTIONS 1000
#define MAX_LIMITS 50

#define DATE_LEN 11        /* "YYYY-MM-DD" + '\0' */
#define CATEGORY_LEN 32
#define DESCRIPTION_LEN 64
#define LINE_LEN 256

#define DATA_FILE "budget.txt"

typedef enum {
    INCOME = 0,
    EXPENSE = 1
} TransactionType;

typedef struct {
    int id;
    char date[DATE_LEN];
    TransactionType type;
    char category[CATEGORY_LEN];
    char description[DESCRIPTION_LEN];
    double amount; /* всегда хранится как положительное число */
} Transaction;

typedef struct {
    char category[CATEGORY_LEN];
    double limit;
} BudgetLimit;

/* ------------------------------------------------------------- */
/* Глобальное состояние программы                                */
/*                                                                */
/* Чтобы не таскать указатели через каждую функцию, весь список   */
/* операций и лимитов хранится в двух простых глобальных массивах.*/
/* ------------------------------------------------------------- */

static Transaction transactions[MAX_TRANSACTIONS];
static int transaction_count = 0;
static int next_id = 1;

static BudgetLimit limits[MAX_LIMITS];
static int limit_count = 0;

/* ------------------------------------------------------------- */
/* Вспомогательные функции ввода                                 */
/* ------------------------------------------------------------- */

/* Читает одну строку с клавиатуры и убирает символ перевода строки. */
static void read_line(char *buffer, int size) {
    if (fgets(buffer, size, stdin)) {
        size_t len = strlen(buffer);
        if (len > 0 && buffer[len - 1] == '\n') {
            buffer[len - 1] = '\0';
        } else {
            /* Введённая строка была длиннее буфера (или ровно впритык
               заполнила его), поэтому символ '\n' ещё не считан и
               остаётся во входном потоке. Дочитываем и отбрасываем
               остаток строки, чтобы он не "съел" следующий ввод. */
            int c;
            while ((c = getchar()) != '\n' && c != EOF) {
                /* отбрасываем лишние символы */
            }
        }
    } else {
        buffer[0] = '\0';
    }
}

static int read_int(const char *prompt) {
    char line[LINE_LEN];
    printf("%s", prompt);
    read_line(line, sizeof(line));
    return atoi(line);
}

static double read_double(const char *prompt) {
    char line[LINE_LEN];
    printf("%s", prompt);
    read_line(line, sizeof(line));
    return atof(line);
}

static void read_text(const char *prompt, char *buffer, int size) {
    printf("%s", prompt);
    read_line(buffer, size);
}

/* Печатает "Доход" или "Расход" по типу операции. */
static const char *type_name(TransactionType type) {
    return type == INCOME ? "Доход" : "Расход";
}

/* ------------------------------------------------------------- */
/* Работа с лимитами бюджета                                     */
/* ------------------------------------------------------------- */

/* Ищет лимит для категории. Возвращает индекс или -1, если не найден. */
static int find_limit_index(const char *category) {
    int i;
    for (i = 0; i < limit_count; i++) {
        if (strcmp(limits[i].category, category) == 0) {
            return i;
        }
    }
    return -1;
}

static void set_budget_limit(void) {
    char category[CATEGORY_LEN];
    double amount;
    int index;

    read_text("Категория: ", category, sizeof(category));
    amount = read_double("Лимит расходов на месяц/период: ");

    index = find_limit_index(category);
    if (index == -1) {
        if (limit_count >= MAX_LIMITS) {
            printf("Достигнут предел количества лимитов (%d).\n", MAX_LIMITS);
            return;
        }
        index = limit_count;
        limit_count++;
        strncpy(limits[index].category, category, CATEGORY_LEN - 1);
        limits[index].category[CATEGORY_LEN - 1] = '\0';
    }

    limits[index].limit = amount;
    printf("Лимит для категории \"%s\" установлен: %.2f\n", category, amount);
}

/* Считает сумму всех расходов по категории. */
static double sum_expenses_in_category(const char *category) {
    double total = 0.0;
    int i;
    for (i = 0; i < transaction_count; i++) {
        if (transactions[i].type == EXPENSE &&
            strcmp(transactions[i].category, category) == 0) {
            total += transactions[i].amount;
        }
    }
    return total;
}

/* Проверяет лимит по категории и выводит предупреждение при превышении. */
static void check_budget_limit(const char *category) {
    int index = find_limit_index(category);
    double spent;

    if (index == -1) {
        return; /* для этой категории лимит не задан */
    }

    spent = sum_expenses_in_category(category);
    if (spent > limits[index].limit) {
        printf("ВНИМАНИЕ: превышен лимит по категории \"%s\"! "
               "Потрачено %.2f из %.2f\n",
               category, spent, limits[index].limit);
    }
}

/* ------------------------------------------------------------- */
/* Добавление, удаление и поиск операций                         */
/* ------------------------------------------------------------- */

static void add_transaction(void) {
    Transaction t;
    int type_choice;

    if (transaction_count >= MAX_TRANSACTIONS) {
        printf("Достигнут предел количества операций (%d).\n", MAX_TRANSACTIONS);
        return;
    }

    t.id = next_id;

    read_text("Дата (ГГГГ-ММ-ДД): ", t.date, sizeof(t.date));

    type_choice = read_int("Тип (0 - доход, 1 - расход): ");
    t.type = (type_choice == 0) ? INCOME : EXPENSE;

    read_text("Категория: ", t.category, sizeof(t.category));
    read_text("Описание: ", t.description, sizeof(t.description));
    t.amount = read_double("Сумма: ");

    if (t.amount < 0) {
        t.amount = -t.amount; /* сумма всегда хранится положительной */
    }

    transactions[transaction_count] = t;
    transaction_count++;
    next_id++;

    printf("Операция добавлена (id=%d).\n", t.id);

    if (t.type == EXPENSE) {
        check_budget_limit(t.category);
    }
}

/* Ищет индекс операции по id. Возвращает -1, если не найдена. */
static int find_transaction_index(int id) {
    int i;
    for (i = 0; i < transaction_count; i++) {
        if (transactions[i].id == id) {
            return i;
        }
    }
    return -1;
}

static void delete_transaction(void) {
    int id = read_int("Введите id операции для удаления: ");
    int index = find_transaction_index(id);
    int i;

    if (index == -1) {
        printf("Операция с id=%d не найдена.\n", id);
        return;
    }

    /* Сдвигаем все последующие операции на одну позицию влево,
       чтобы в массиве не осталось "дырки". */
    for (i = index; i < transaction_count - 1; i++) {
        transactions[i] = transactions[i + 1];
    }
    transaction_count--;

    printf("Операция с id=%d удалена.\n", id);
}

/* ------------------------------------------------------------- */
/* Сортировка                                                     */
/* ------------------------------------------------------------- */

/* Сортировка вставками по дате (по возрастанию). Простая и понятная
   сортировка: на каждом шаге вставляем очередной элемент в уже
   отсортированную часть массива в нужное место. */
static void sort_by_date(void) {
    int i, j;
    Transaction key;

    for (i = 1; i < transaction_count; i++) {
        key = transactions[i];
        j = i - 1;
        while (j >= 0 && strcmp(transactions[j].date, key.date) > 0) {
            transactions[j + 1] = transactions[j];
            j--;
        }
        transactions[j + 1] = key;
    }
}

/* ------------------------------------------------------------- */
/* Вывод списков и отчётов                                       */
/* ------------------------------------------------------------- */

static void print_transaction(const Transaction *t) {
    printf("%-4d %-10s %-7s %-15s %-25s %10.2f\n",
           t->id, t->date, type_name(t->type), t->category,
           t->description, t->amount);
}

static void print_header(void) {
    printf("%-4s %-10s %-7s %-15s %-25s %10s\n",
           "ID", "Дата", "Тип", "Категория", "Описание", "Сумма");
}

static void print_all(void) {
    int i;

    if (transaction_count == 0) {
        printf("Список операций пуст.\n");
        return;
    }

    sort_by_date();

    print_header();
    for (i = 0; i < transaction_count; i++) {
        print_transaction(&transactions[i]);
    }
}

static void print_by_category(void) {
    char category[CATEGORY_LEN];
    int i;
    int found = 0;

    read_text("Категория: ", category, sizeof(category));

    print_header();
    for (i = 0; i < transaction_count; i++) {
        if (strcmp(transactions[i].category, category) == 0) {
            print_transaction(&transactions[i]);
            found = 1;
        }
    }

    if (!found) {
        printf("По категории \"%s\" операций не найдено.\n", category);
    }
}

/* Печатает общие итоги: сумма доходов, сумма расходов, баланс. */
static void print_summary(void) {
    double income_total = 0.0;
    double expense_total = 0.0;
    int i;

    for (i = 0; i < transaction_count; i++) {
        if (transactions[i].type == INCOME) {
            income_total += transactions[i].amount;
        } else {
            expense_total += transactions[i].amount;
        }
    }

    printf("Доходы:  %.2f\n", income_total);
    printf("Расходы: %.2f\n", expense_total);
    printf("Баланс:  %.2f\n", income_total - expense_total);
}

/* Возвращает 1, если категория уже встречалась в массиве seen
   на позициях [0, count), иначе 0. Нужно, чтобы не считать одну
   и ту же категорию несколько раз. */
static int category_already_seen(char seen[][CATEGORY_LEN], int count, const char *category) {
    int i;
    for (i = 0; i < count; i++) {
        if (strcmp(seen[i], category) == 0) {
            return 1;
        }
    }
    return 0;
}

static void print_summary_by_category(void) {
    char seen[MAX_TRANSACTIONS][CATEGORY_LEN];
    int seen_count = 0;
    int i;

    if (transaction_count == 0) {
        printf("Список операций пуст.\n");
        return;
    }

    printf("%-15s %12s %12s\n", "Категория", "Доход", "Расход");

    for (i = 0; i < transaction_count; i++) {
        const char *category = transactions[i].category;

        if (category_already_seen(seen, seen_count, category)) {
            continue;
        }

        {
            double income_total = 0.0;
            double expense_total = 0.0;
            int j;

            for (j = 0; j < transaction_count; j++) {
                if (strcmp(transactions[j].category, category) != 0) {
                    continue;
                }
                if (transactions[j].type == INCOME) {
                    income_total += transactions[j].amount;
                } else {
                    expense_total += transactions[j].amount;
                }
            }

            printf("%-15s %12.2f %12.2f\n", category, income_total, expense_total);
        }

        strncpy(seen[seen_count], category, CATEGORY_LEN - 1);
        seen[seen_count][CATEGORY_LEN - 1] = '\0';
        seen_count++;
    }
}

/* ------------------------------------------------------------- */
/* Сохранение и загрузка из файла                                 */
/*                                                                */
/* Формат файла — обычный текст, одна операция на строку, поля    */
/* разделены символом '|':                                        */
/*   id|дата|тип|категория|описание|сумма                         */
/* ------------------------------------------------------------- */

static void save_to_file(void) {
    FILE *file = fopen(DATA_FILE, "w");
    int i;

    if (!file) {
        printf("Не удалось открыть файл \"%s\" для записи.\n", DATA_FILE);
        return;
    }

    for (i = 0; i < transaction_count; i++) {
        const Transaction *t = &transactions[i];
        fprintf(file, "%d|%s|%d|%s|%s|%.2f\n",
                t->id, t->date, (int)t->type, t->category, t->description, t->amount);
    }

    fclose(file);
    printf("Сохранено %d операций в файл \"%s\".\n", transaction_count, DATA_FILE);
}

/* Разбирает одну строку файла на поля по символу '|' и заполняет
   структуру Transaction. Возвращает 1 при успехе, 0 при ошибке. */
static int parse_transaction_line(char *line, Transaction *t) {
    char *field;

    field = strtok(line, "|");
    if (!field) return 0;
    t->id = atoi(field);

    field = strtok(NULL, "|");
    if (!field) return 0;
    strncpy(t->date, field, DATE_LEN - 1);
    t->date[DATE_LEN - 1] = '\0';

    field = strtok(NULL, "|");
    if (!field) return 0;
    t->type = (atoi(field) == 0) ? INCOME : EXPENSE;

    field = strtok(NULL, "|");
    if (!field) return 0;
    strncpy(t->category, field, CATEGORY_LEN - 1);
    t->category[CATEGORY_LEN - 1] = '\0';

    field = strtok(NULL, "|");
    if (!field) return 0;
    strncpy(t->description, field, DESCRIPTION_LEN - 1);
    t->description[DESCRIPTION_LEN - 1] = '\0';

    field = strtok(NULL, "|");
    if (!field) return 0;
    t->amount = atof(field);

    return 1;
}

static void load_from_file(void) {
    FILE *file = fopen(DATA_FILE, "r");
    char line[LINE_LEN];
    int loaded = 0;

    if (!file) {
        printf("Файл \"%s\" не найден.\n", DATA_FILE);
        return;
    }

    transaction_count = 0;
    next_id = 1;

    while (fgets(line, sizeof(line), file) && transaction_count < MAX_TRANSACTIONS) {
        Transaction t;
        size_t len = strlen(line);

        if (len > 0 && line[len - 1] == '\n') {
            line[len - 1] = '\0';
        }
        if (line[0] == '\0') {
            continue; /* пропускаем пустые строки */
        }

        if (parse_transaction_line(line, &t)) {
            transactions[transaction_count] = t;
            transaction_count++;
            loaded++;
            if (t.id >= next_id) {
                next_id = t.id + 1;
            }
        }
    }

    fclose(file);
    printf("Загружено %d операций из файла \"%s\".\n", loaded, DATA_FILE);
}

/* ------------------------------------------------------------- */
/* Меню и точка входа                                            */
/* ------------------------------------------------------------- */

static void print_menu(void) {
    printf("\n=== Трекер расходов ===\n");
    printf("1. Добавить операцию\n");
    printf("2. Показать все операции\n");
    printf("3. Показать операции по категории\n");
    printf("4. Удалить операцию по id\n");
    printf("5. Итоги: доходы / расходы / баланс\n");
    printf("6. Итоги по категориям\n");
    printf("7. Установить лимит бюджета для категории\n");
    printf("8. Сохранить в файл\n");
    printf("9. Загрузить из файла\n");
    printf("0. Выход\n");
}

int main(void) {
    int choice;
    int running = 1;

    printf("Добро пожаловать в трекер расходов!\n");

    while (running) {
        print_menu();
        choice = read_int("Выберите пункт меню: ");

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
                running = 0;
                printf("До свидания!\n");
                break;
            default:
                printf("Неизвестный пункт меню, попробуйте ещё раз.\n");
                break;
        }
    }

    return 0;
}
