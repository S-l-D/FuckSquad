/**
 * @file Parser.h
 * @brief Чтение входного JSON-файла
 * @author Dmitry
 */

#pragma once

#include "DataBase.h"

#include <istream>
#include <ostream>
#include <string>

namespace tetris {

class Parser {
public:
  /**
   * @brief Считывает JSON-файл, вызывает parseStream
   * @param Путь к файлу
   * @param Ссылка обьект на базу данных
   */
  static void parseFile(const std::string &filepath, DataBase &db);

  /**
   * @brief Считывает записи JSON из входного потока. Процедура заполнения бд
   */
  static void parseStream(std::istream &input_stream, DataBase &db);

  /**
   * @brief Записывает выходной JSON-файл с координатами размещения ячеек (без секции nets).
   */
  static void writeFile(const std::string &filepath, const DataBase &db);

  /**
   * @brief Записывает выходной JSON в поток вывода.
   */
  static void writeStream(std::ostream &output_stream, const DataBase &db);
};

} // namespace tetris