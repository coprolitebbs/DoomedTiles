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

//main.c — "верхний слой" интерактивной сказки: игровая логика.
//Этот слой не знает ничего о платформе: он пользуется только
//интерфейсом posix_funcs.h (загрузка сказки, отрисовка, ввод).
//Для переноса на другую ОС достаточно написать свой «нижний слой»
//с теми же функциями и собрать его вместе с этим файлом.
//Правила игры:
//   - на каждом шаге показываются только действия, у которых задан
//     переход (a_direct != 0) и есть текст;
//   - шаг без видимых действий — концовка сказки;
//   - первый шаг файла сказки — начало истории.


#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#include "fairy.h"
#include "posix_funcs.h"

#define DEFAULT_STORY "snow_white_kids.txt"

//Какие действия шага показывать игроку.
//Возвращает количество видимых действий и их индексы через idx
static size_t visible_actions(const onestep_t *st, int *idx)
{
    size_t n = 0;
    int i;

    for (i = 0; i < MAX_QUESTIONS; i++)
        if (st->a_direct[i] != 0 && st->actions[i][0] != '\0')
            idx[n++] = i;
    return n;
}

//Шагов-концовок в сказке (у всех a_direct == 0)
static size_t count_endings(const onestep_t *steps, size_t count)
{
    size_t e = 0, i;
    int a, any;

    for (i = 0; i < count; i++) {
        any = 0;
        for (a = 0; a < MAX_QUESTIONS; a++)
            if (steps[i].a_direct[a] != 0)
                any = 1;
        if (!any)
            e++;
    }
    return e;
}

int main(int argc, char **argv)
{
    const char *path = (argc > 1) ? argv[1] : DEFAULT_STORY;
    onestep_t *steps;
    size_t count = 0, endings;
    const onestep_t *cur;
    int quit = 0;

    pl_console_init();

    steps = pl_story_load(path, &count);
    if (steps == NULL)
        return 1;

    endings = count_endings(steps, count);

    //------------------- заставка -------------------
    pl_screen_clear();
    pl_text_print_accent("==============================================");
    pl_text_print_accent("            ИНТЕРАКТИВНАЯ СКАЗКА");
    pl_text_print_accent("==============================================");
    printf("Файл сказки: %s\n", path);
    printf("Шагов в сказке: %lu, концовок: %lu\n\n",
           (unsigned long)count, (unsigned long)endings);
    pl_text_print("Правила: читай текст шага и выбирай действие по номеру.");
    pl_text_print("Шаг, у которого нет ни одного действия, — конец сказки.");
    pl_text_print("");
    pl_text_print("Нажми Enter, чтобы начать...");
    fflush(stdout);
    if (!pl_wait_enter()) {
        pl_story_free(steps);
        return 0;
    }

    //------------------- игровой цикл -------------------
    cur = &steps[0]; //первый шаг файла — начало сказки

    while (!quit) {
        int vis[MAX_QUESTIONS];
        const char *menu[MAX_QUESTIONS];
        size_t nvis, k;
        int chosen;

        nvis = visible_actions(cur, vis);
        for (k = 0; k < nvis; k++)
            menu[k] = cur->actions[vis[k]];

        pl_screen_clear();
        pl_draw_step(cur->name, cur->description, menu, nvis);

        if (nvis == 0) {
            //шаг без продолжений — концовка
            pl_text_print("");
            pl_text_print_accent("---------------- КОНЕЦ СКАЗКИ ----------------");
            for (;;) {
                char ans[16];

                pl_text_print("");
                pl_text_print("Сыграть ещё раз? Введи 1 (да) или 2 (нет): ");
                fflush(stdout);
                if (!pl_input_read(ans, sizeof ans)) {
                    quit = 1;
                    break;
                }
                if (ans[0] == '1') {
                    cur = &steps[0];
                    break;
                }
                if (ans[0] == '2') {
                    quit = 1;
                    break;
                }
                pl_text_print("Не понял. Введи цифру 1 или 2:");
            }
            continue;
        }

        //------------------- выбор действия -------------------
        chosen = -1;
        while (chosen < 0 && !quit) {
            char ln[64];
            char *end;
            long v;

            if (!pl_input_read(ln, sizeof ln)) {
                quit = 1;            //конец ввода: прощаемся
                break;
            }
            v = strtol(ln, &end, 10);
            while (isspace((unsigned char)*end))
                end++;
            if (v >= 1 && v <= (long)nvis && *end == '\0')
                chosen = (int)v - 1;
            else {
                printf("\nНет такого действия. Введи номер от 1 до %lu: ",
                       (unsigned long)nvis);
                fflush(stdout);
            }
        }
        if (quit)
            break;

        {
            uint32_t next_num = cur->a_direct[vis[chosen]];
            const onestep_t *next = pl_story_find_step(steps, count, next_num);

            if (next == NULL) {
                //не должно случаться: переходы проверяются при загрузке
                pl_text_print("Ошибка в файле сказки: шаг не найден. "
                              "Игра остановлена.");
                quit = 1;
            } else {
                cur = next;
            }
        }
    }

    pl_text_print("");
    pl_text_print("До встречи в других сказках!");
    pl_story_free(steps);
    return 0;
}
