/**
 * @file Verificator.hpp
 * @brief Проверка входного JSON-файла и формирование отчёта об ошибках.
 * @author Dmitry
 */

#pragma once

#include <nlohmann/json.hpp>

#include <cstddef>
#include <iosfwd>
#include <optional>
#include <string>
#include <vector>

namespace tetris {

/// Уровень диагностики.
enum class Severity { Warning, Error };

/**
 * @brief Одна диагностическая запись.
 *
 * path    — человекочитаемый путь, например "cells[4].width";
 * pointer — RFC 6901 JSON Pointer, например "/cells/4/width".
 */
struct Diagnostic {
  Severity severity{Severity::Error};
  std::string code;
  std::string path;
  std::string pointer;
  std::string message;
  /// JSON null означает «поле отсутствует».
  nlohmann::json actual{};
  nlohmann::json expected{};
  /// Этап, на котором обнаружена проблема: "input", "placement", "internal".
  std::string stage{"input"};
};

/**
 * @brief Полный отчёт проверки. Хранит все диагностики, а не только первую.
 */
class ValidationReport {
public:
  std::vector<Diagnostic> diagnostics;

  /// true, если нет ни одной ошибки (предупреждения не блокируют работу).
  bool ok() const noexcept;

  std::size_t errorCount() const noexcept;
  std::size_t warningCount() const noexcept;

  /// Есть ли диагностика с указанным кодом.
  bool hasCode(const std::string& code) const noexcept;

  void add(Diagnostic diagnostic);

  /// Детерминированная сортировка: ошибки раньше предупреждений, затем path/code.
  void sort();

  /// Сериализация в структуру errors.json.
  nlohmann::json toJson(const std::string& source) const;

  /// Печать в человекочитаемом виде.
  void print(std::ostream& out) const;
};

/**
 * @brief Верификатор входного JSON.
 *
 * Валидация выполняется до Parser и не бросает исключения на ошибках данных:
 * все проблемы накапливаются в ValidationReport.
 */
class Verificator {
public:
  /**
   * @brief Открывает файл, разбирает JSON и проверяет его.
   * @param filepath Путь к входному файлу.
   * @param out_document Разобранный JSON (валиден, если в отчёте нет ошибок).
   */
  static ValidationReport loadAndValidate(const std::string& filepath,
                                          nlohmann::json& out_document);

  /// Проверяет уже разобранный JSON-документ.
  static ValidationReport validate(const nlohmann::json& document,
                                   const std::string& source);

  /// Удобная обёртка для тестов и инструментов, которым не нужен документ.
  static ValidationReport validateFile(const std::string& filepath);

  /**
   * @brief Атомарно записывает errors.json.
   * @return std::nullopt при успехе, иначе текст ошибки.
   */
  static std::optional<std::string>
  writeReportJson(const std::string& filepath, const ValidationReport& report,
                  const std::string& source);
};

namespace ExitCode {
constexpr int kOk = 0;
constexpr int kUsage = 2;
constexpr int kInputInvalid = 65; ///< EX_DATAERR
constexpr int kNoInput = 66;      ///< EX_NOINPUT
constexpr int kInternal = 70;     ///< EX_SOFTWARE
constexpr int kCannotWrite = 73;  ///< EX_CANTCREAT
} // namespace ExitCode

} // namespace tetris
