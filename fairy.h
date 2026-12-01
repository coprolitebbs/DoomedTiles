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

// fairy.h — общие типы интерактивной сказки.
//
// Этот заголовок не зависит от платформы и одинаков для всех
// "нижних слоёв" (posix_funcs.h и будущих реализаций под другие ОС).
//
// Верхний слой (main.c) видит сказку как массив структур onestep_t
// и правила переходов; всё, что связано с операционной системой,
// скрыто в нижнем слое.
#ifndef FAIRY_H
#define FAIRY_H

#include <stddef.h>
#include <stdint.h>

//Ограничения формата сказки
#define MAX_STR_LEN    4096 //длина текста шага (description)
#define MAX_QUESTIONS  3    //количество действий в шаге
#define MAX_NAME_LEN   256  //длина краткого названия шага (name)
#define MAX_ACTION_LEN 512  //длина текста одного действия

// Один шаг интерактивной сказки
typedef struct {
    uint32_t num;                                // номер шага
    char name[MAX_NAME_LEN];                     // название шага («Глава 1»)
    char description[MAX_STR_LEN];               // текст шага
    char actions[MAX_QUESTIONS][MAX_ACTION_LEN]; // тексты действий
    uint32_t a_direct[MAX_QUESTIONS];            // номера шагов, к которым ведут действия;
                                                 //  0 — действие не используется
} onestep_t;

#endif /* FAIRY_H */
