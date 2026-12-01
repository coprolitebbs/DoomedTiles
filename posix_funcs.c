/*
 * Copyright (C) 2026 DoomedTales by Dmitry H
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

//posix_funcs.c — «нижний слой» интерактивной сказки.

//Собирается для Linux, macOS и Windows (MINGW64/MSYS2) из одного файла:
//вся Windows-специфика (кодировка консоли, ANSI-эскейпы, isatty)
//спрятана в #ifdef _WIN32, остальное — обычный POSIX/CRT.
//Здесь сосредоточено всё, что зависит от операционной системы:
//  - загрузка и разбор файла сказки;
//  - вывод текста в терминал (цвета, очистка экрана);
//  - чтение ввода пользователя.
//
// Формат файла сказки:
//
//   {step_num_12}                      — начало секции шага (номер 12);
//   name:                              — метка;
//   Глава 1. Таинственный камень       — значение метки (строка);
//   description:                       — метка;
//   Однажды шла по лесу девочка...     — значение (одна или несколько строк);
//   action1:                           — метка;
//   Потереть камень                    — значение;
//   action2:
//   Пройти мимо
//   action3:                           — пустое действие: не отображается;
//   action1_num=2                      — куда ведёт действие 1 (0 = нет);
//   action2_num=3
//   action3_num=0
//
// Шаг, у которого все три a_direct равны 0, — концовка.


#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#if defined(_WIN32)
#  include <windows.h>
#  include <io.h>                  /* _isatty */
#  define FAIRY_ISATTY(fd) _isatty(fd)
#  ifndef ENABLE_VIRTUAL_TERMINAL_PROCESSING
#    define ENABLE_VIRTUAL_TERMINAL_PROCESSING 0x0004
#  endif
#else
#  include <unistd.h>              /* isatty */
#  define FAIRY_ISATTY(fd) isatty(fd)
#endif

#include "fairy.h"
#include "posix_funcs.h"

// Максимальная длина строки файла (с запасом на длинные описания)
#define LINE_BUF 10240

// Метки, которых может ждать парсер
enum {
    F_NONE = 0, // метка не ждётся
    F_NAME,     // ждём значение для name:
    F_DESC,     // ждём значение для description:
    F_ACT1,     // ждём значение для action1:
    F_ACT2,     // ждём значение для action2:
    F_ACT3      // ждём значение для action3:
};

static int g_color = 0; // печать цветом разрешена (stdout — терминал)

// ==================================================================
//                          СЛУЖЕБНЫЕ ФУНКЦИИ
// ==================================================================

// Обрезка пробелов с обоих концов строки на месте
static void s_trim(char *s)
{
    size_t b = 0;
    size_t e = strlen(s);

    while (b < e && isspace((unsigned char)s[b]))
        b++;
    while (e > b && isspace((unsigned char)s[e - 1]))
        e--;
    if (b > 0)
        memmove(s, s + b, e - b);
    s[e - b] = '\0';
}

// Убирает UTF-8 BOM (если файл сохранён "с BOM").
static void strip_bom(char *s)
{
    const unsigned char *u = (const unsigned char *)s;

    if (u[0] == 0xEFu && u[1] == 0xBBu && u[2] == 0xBFu)
        memmove(s, s + 3, strlen(s) - 2);
}

//Дочитывает и выбрасывает остаток строки (строка не влезла в буфер).
static void drain_line(FILE *fp)
{
    int c;

    while ((c = fgetc(fp)) != EOF && c != '\n')
        ;
}

//Читает строку файла, срезает \n и \r (файлы из Windows).
//Возвращает 1 при успехе, 0 при конце файла.
static int read_line(FILE *fp, char *buf, size_t size, unsigned long *too_long)
{
    size_t len;

    if (fgets(buf, (int)size, fp) == NULL)
        return 0;
    len = strlen(buf);
    if (len + 1 >= size && buf[len - 1] != '\n') {
        drain_line(fp);
        (*too_long)++;
    }
    while (len > 0 && (buf[len - 1] == '\n' || buf[len - 1] == '\r'))
        buf[--len] = '\0';
    return 1;
}

//Строка-маркер секции: "{step_num_N}" или "{N}"
static int parse_marker(const char *s, uint32_t *num)
{
    size_t n = strlen(s);
    const char *p, *end;
    char tmp[16];
    size_t k = 0;

    if (n < 3 || s[0] != '{' || s[n - 1] != '}')
        return 0;
    p = s + 1;
    end = s + n - 1;
    if (strncmp(p, "step_num_", 9) == 0)
        p += 9;
    if (p >= end || !isdigit((unsigned char)*p))
        return 0;
    while (p < end && isdigit((unsigned char)*p) && k + 1 < sizeof tmp)
        tmp[k++] = *p++;
    tmp[k] = '\0';
    *num = (uint32_t)strtoul(tmp, NULL, 10);
    return 1;
}

//Метка-строка: name:, description:, action1:..action3:.
static int label_of(const char *s)
{
    if (strcmp(s, "name:") == 0)
        return F_NAME;
    if (strcmp(s, "description:") == 0)
        return F_DESC;
    if (strcmp(s, "action1:") == 0)
        return F_ACT1;
    if (strcmp(s, "action2:") == 0)
        return F_ACT2;
    if (strcmp(s, "action3:") == 0)
        return F_ACT3;
    return F_NONE;
}

//Строка вида "actionN_num=X"
static int parse_direct(const char *s, int *idx, uint32_t *target)
{
    int i = 0;
    unsigned long v = 0;

    if (sscanf(s, "action%d_num=%lu", &i, &v) == 2 &&
        i >= 1 && i <= MAX_QUESTIONS) {
        *idx = i - 1;
        *target = (uint32_t)v;
        return 1;
    }
    return 0;
}

//Добавляет текст к полю с контролем длины.
//sep — разделитель между частями значения (' ' или '\n')
static void field_append(char *field, size_t cap, const char *text, char sep)
{
    size_t cur = strlen(field);

    if (cur + 1 >= cap)
        return;                          //поле уже заполнено до конца
    if (cur > 0 && sep != '\0')
        field[cur++] = sep;
    snprintf(field + cur, cap - cur, "%s", text);
}

//Поиск шага по номеру (линейный поиск — шагов в сказке немного)
static const onestep_t *find_step_num(const onestep_t *steps, size_t count,
                                      uint32_t num)
{
    size_t i;

    for (i = 0; i < count; i++)
        if (steps[i].num == num)
            return &steps[i];
    return NULL;
}

//==================================================================
//                        ЗАГРУЗКА СКАЗКИ
//==================================================================

onestep_t *pl_story_load(const char *path, size_t *count)
{
    FILE *fp;
    onestep_t *steps = NULL;
    size_t n = 0, cap = 0, i;
    int pending = F_NONE;
    int first = 1;
    int failed = 0;
    unsigned long lineno = 0, too_long = 0;
    char line[LINE_BUF];

    *count = 0;
    fp = fopen(path, "rb");
    if (fp == NULL) {
        fprintf(stderr, "ошибка: не могу открыть файл сказки \"%s\"\n", path);
        return NULL;
    }

    while (!failed && read_line(fp, line, sizeof line, &too_long)) {
        uint32_t num, tgt;
        int lab, aidx;

        lineno++;
        if (first) {
            strip_bom(line);
            first = 0;
        }
        s_trim(line);

        if (line[0] == '\0') {
            /* пустая строка; внутри description разделяет абзацы */
            if (pending == F_DESC && n > 0)
                field_append(steps[n - 1].description, MAX_STR_LEN, "", '\n');
            continue;
        }

        if (parse_marker(line, &num)) {
            if (n == cap) {
                onestep_t *tmp;

                cap = cap ? cap * 2 : 16;
                tmp = (onestep_t *)realloc(steps, cap * sizeof *steps);
                if (tmp == NULL) {
                    fprintf(stderr, "ошибка: не хватает памяти\n");
                    failed = 1;
                    continue;
                }
                steps = tmp;
            }
            memset(&steps[n], 0, sizeof steps[n]);
            steps[n].num = num;
            n++;
            pending = F_NONE;
            continue;
        }

        lab = label_of(line);
        if (lab != F_NONE) {
            if (n == 0) {
                fprintf(stderr, "ошибка: %s:%lu: метка \"%s\" до первой "
                                "секции {step_num_N}\n", path, lineno, line);
                failed = 1;
                continue;
            }
            pending = lab;
            continue;
        }

        if (parse_direct(line, &aidx, &tgt)) {
            if (n == 0) {
                fprintf(stderr, "ошибка: %s:%lu: \"%s\" до первой секции "
                                "{step_num_N}\n", path, lineno, line);
                failed = 1;
                continue;
            }
            steps[n - 1].a_direct[aidx] = tgt;
            continue;
        }

        //дальше идут только строки-значения после метки
        if (n == 0) {
            fprintf(stderr, "ошибка: %s:%lu: текст до первой секции "
                            "{step_num_N}: \"%s\"\n", path, lineno, line);
            failed = 1;
            continue;
        }
        if (pending == F_NONE) {
            fprintf(stderr, "ошибка: %s:%lu: строка без метки (ожидались "
                            "name:, description:, action1..3: или "
                            "actionN_num=X): \"%s\"\n", path, lineno, line);
            failed = 1;
            continue;
        }

        switch (pending) {
        case F_NAME:
            field_append(steps[n - 1].name, MAX_NAME_LEN, line, ' ');
            break;
        case F_DESC:
            field_append(steps[n - 1].description, MAX_STR_LEN, line, '\n');
            break;
        case F_ACT1:
            field_append(steps[n - 1].actions[0], MAX_ACTION_LEN, line, ' ');
            break;
        case F_ACT2:
            field_append(steps[n - 1].actions[1], MAX_ACTION_LEN, line, ' ');
            break;
        case F_ACT3:
            field_append(steps[n - 1].actions[2], MAX_ACTION_LEN, line, ' ');
            break;
        default:
            break;
        }
    }
    fclose(fp);

    if (too_long > 0)
        fprintf(stderr, "предупреждение: %lu слишком длинных строк обрезано\n",
                too_long);
    if (failed) {
        free(steps);
        return NULL;
    }
    if (n == 0) {
        fprintf(stderr, "ошибка: в \"%s\" нет ни одной секции {step_num_N}\n",
                path);
        return NULL;
    }

    //---------------- проверка целостности ----------------

    for (i = 0; i < n && !failed; i++) {
        int a;
        size_t j;
        const onestep_t *st = &steps[i];

        for (a = 0; a < MAX_QUESTIONS; a++) {
            if (st->a_direct[a] != 0 &&
                find_step_num(steps, n, st->a_direct[a]) == NULL) {
                fprintf(stderr, "ошибка: шаг %lu: действие %d ведёт к "
                                "несуществующему шагу %lu\n",
                        (unsigned long)st->num, a + 1,
                        (unsigned long)st->a_direct[a]);
                failed = 1;
            }
            if (st->a_direct[a] == 0 && st->actions[a][0] != '\0')
                fprintf(stderr, "предупреждение: шаг %lu: у действия %d есть "
                                "текст, но переход не задан — оно будет "
                                "скрыто\n", (unsigned long)st->num, a + 1);
        }
        for (j = 0; j < i; j++) {
            if (steps[j].num == st->num) {
                fprintf(stderr, "ошибка: шаг с номером %lu встречается "
                                "дважды\n", (unsigned long)st->num);
                failed = 1;
            }
        }
    }

    //шаги, до которых нельзя дойти от стартового шага
    if (!failed) {
        size_t *stack = (size_t *)malloc(n * sizeof *stack);
        char *seen = (char *)calloc(n, 1);

        if (stack != NULL && seen != NULL) {
            size_t top = 0, k;
            int a;

            stack[top++] = 0;
            seen[0] = 1;
            while (top > 0) {
                const onestep_t *st = &steps[stack[--top]];

                for (a = 0; a < MAX_QUESTIONS; a++) {
                    if (st->a_direct[a] == 0)
                        continue;
                    for (k = 0; k < n; k++)
                        if (steps[k].num == st->a_direct[a] && !seen[k]) {
                            seen[k] = 1;
                            stack[top++] = k;
                            break;
                        }
                }
            }
            for (k = 0; k < n; k++)
                if (!seen[k])
                    fprintf(stderr, "предупреждение: шаг %lu недостижим от "
                                    "стартового шага\n",
                            (unsigned long)steps[k].num);
        }
        free(stack);
        free(seen);
    }

    if (failed) {
        free(steps);
        return NULL;
    }

    *count = n;
    return steps;
}

void pl_story_free(onestep_t *steps)
{
    free(steps);
}

const onestep_t *pl_story_find_step(const onestep_t *steps, size_t count,
                                    uint32_t num)
{
    return find_step_num(steps, count, num);
}

//==================================================================
//                         КОНСОЛЬ
//==================================================================

void pl_console_init(void)
{
#if defined(_WIN32)
    //Русский текст в UTF-8 и ANSI-эскейпы в консоли Windows 10+
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
    {
        HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
        DWORD mode = 0;

        if (hOut != INVALID_HANDLE_VALUE && GetConsoleMode(hOut, &mode))
            SetConsoleMode(hOut, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    }
#endif
    g_color = FAIRY_ISATTY(fileno(stdout)) ? 1 : 0;
}

void pl_screen_clear(void)
{
    // ANSI-управление: работает в терминалах Linux/macOS,
    // в Windows 10+ — после включения VT-режима в pl_console_init().
    fputs("\033[2J\033[H", stdout);
    fflush(stdout);
}

void pl_text_print(const char *s)
{
    fputs(s, stdout);
    fputc('\n', stdout);
}

void pl_text_print_accent(const char *s)
{
    if (g_color)
        fputs("\033[1;36m", stdout);
    fputs(s, stdout);
    if (g_color)
        fputs("\033[0m", stdout);
    fputc('\n', stdout);
}

void pl_draw_step(const char *name, const char *description,
                  const char *const actions[], size_t actions_count)
{
    size_t i;

    if (g_color)
        fputs("\033[1;36m", stdout);
    printf("=== %s ===\n",
           (name != NULL && name[0] != '\0') ? name : "Шаг");
    if (g_color)
        fputs("\033[0m", stdout);

    if (description != NULL && description[0] != '\0') {
        fputs(description, stdout);
        fputc('\n', stdout);
    }

    if (actions_count > 0) {
        fputc('\n', stdout);
        if (g_color)
            fputs("\033[1;33m", stdout);
        fputs("Что ты будешь делать?", stdout);
        if (g_color)
            fputs("\033[0m", stdout);
        fputc('\n', stdout);

        for (i = 0; i < actions_count; i++) {
            if (g_color)
                fputs("\033[1;33m", stdout);
            printf("  %lu) ", (unsigned long)(i + 1));
            if (g_color)
                fputs("\033[0m", stdout);
            fputs(actions[i] != NULL ? actions[i] : "", stdout);
            fputc('\n', stdout);
        }
        fputc('\n', stdout);
        fputs("Твой выбор (номер действия): ", stdout);
        fflush(stdout);
    }
}

int pl_input_read(char *buf, size_t bufsize)
{
    size_t len;

    if (fgets(buf, (int)bufsize, stdin) == NULL)
        return 0;
    len = strlen(buf);
    if (len + 1 >= bufsize && buf[len - 1] != '\n') {
        int c;

        while ((c = fgetc(stdin)) != EOF && c != '\n')
            ;
    }
    while (len > 0 && (buf[len - 1] == '\n' || buf[len - 1] == '\r'))
        buf[--len] = '\0';
    return 1;
}

int pl_wait_enter(void)
{
    char tmp[16];

    return pl_input_read(tmp, sizeof tmp);
}
