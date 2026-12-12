/**
 * @file Parser.h
 * @brief Чтение входного JSON-файла
 * @author Dmitry
 */

#pragma once

#include "DataBase.h"

#include <nlohmann/json.hpp>

#include <istream>
#include <ostream>
#include <string>

namespace tetris {

class Parser {
public:
  /**
   * @brief Считывает JSON-файл без заполнения базы данных.
   * @param Путь к файлу
   * @return Разобранный JSON-документ
   */
  static nlohmann::json readFile(const std::string &filepath);

  /**
   * @brief Считывает JSON из входного потока без заполнения базы данных.
   */
  static nlohmann::json readStream(std::istream &input_stream);

  /**
   * @brief Заполняет базу данных по уже разобранному JSON-документу.
   */
  static void parseJson(const nlohmann::json &document, DataBase &db);

  /**
   * @brief Считывает JSON-файл и заполняет базу данных.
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