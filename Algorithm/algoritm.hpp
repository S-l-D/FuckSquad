#pragma once

#include "DataBase.h"

namespace tetris {

/**
 * @brief Считает взвешенный HPWL цепей ячейки с уже размещёнными контактами.
 * @param cell Размещаемая ячейка.
 * @param pos_x Координата X кандидата.
 * @param pos_y Координата Y кандидата.
 * @param design База данных для поиска контактов цепей.
 * @return Сумма взвешенных HPWL, ограниченная диапазоном int64_t.
 */
int64_t CalculateHPWL(const Cell &cell, int32_t pos_x, int32_t pos_y,
                      const DataBase &design);

/**
 * @brief Размещает стандартные ячейки в порядке базы по настроенной функции стоимости.
 * @param design База данных с ячейками, строками и параметрами размещения.
 * @return true, если размещены все стандартные ячейки; иначе сохраняет частичный результат.
 */
bool plasment(DataBase &design);

} // namespace tetris
