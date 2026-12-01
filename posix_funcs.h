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

// posix_funcs.h — интерфейс «нижнего слоя» интерактивной сказки.
//
// Реализация — в posix_funcs.c (Linux, macOS, Windows под MINGW64).
// Под эту же спецификацию можно написать нижний слой для любой другой
// платформы, не меняя ни строки в main.c: достаточно собрать проект
// с новой реализацией этих же функций.

#ifndef POSIX_FUNCS_H
#define POSIX_FUNCS_H

#include <stddef.h>
#include "fairy.h"

// ------------------- Загрузка сказки -------------------

// Читает файл сказки и возвращает массив шагов (в порядке следования
// секций в файле) и их количество через *count. Первый шаг массива —
// начало сказки. При ошибке возвращает NULL и печатает причину в stderr.
// Освободить массив: pl_story_free()
onestep_t *pl_story_load(const char *path, size_t *count);

void pl_story_free(onestep_t *steps);

// Поиск шага по номеру (NULL, если шага с таким номером нет)
const onestep_t *pl_story_find_step(const onestep_t *steps, size_t count,
                                    uint32_t num);

// ------------------- Консоль ---------------------------

void pl_console_init(void);               // настройка консоли, один раз
void pl_screen_clear(void);               // очистка экрана
void pl_text_print(const char *s);        // печать строки
void pl_text_print_accent(const char *s); // печать выделенной строки

// Рисует шаг: заголовок, текст и меню действий.
// Если actions_count == 0, меню не рисуется (это концовка)
void pl_draw_step(const char *name, const char *description,
                  const char *const actions[], size_t actions_count);

//------------------- Ввод ------------------------------

// Читает строку от пользователя (без \n). 1 — успех, 0 — конец ввода
int pl_input_read(char *buf, size_t bufsize);

// Ждёт нажатия Enter. 1 — успех, 0 — конец ввода
int pl_wait_enter(void);

#endif /* POSIX_FUNCS_H */
