#include "DataBase.h"
#include "Parser.h"
#include "Verificator.hpp"
#include "algoritm.hpp"

#include <fstream>
#include <iostream>
#include <optional>
#include <string>
#include <vector>

namespace {

constexpr const char *kDefaultOutputPath = "output.json";
constexpr const char *kDefaultErrorsPath = "errors.json";

void printUsage(const char *program) {
  std::cerr << "Usage: " << program
            << " <input.json> [--output <path>] [--errors <path>]\n"
            << "  tetris_params.cost_function: skyline_height (default), "
               "skyline_area, hpwl, combined\n"
            << "  Defaults: ./" << kDefaultOutputPath << " and ./"
            << kDefaultErrorsPath << "\n";
}

/// Записывает пустой JSON-объект (используется, когда размещение не выполнялось).
std::optional<std::string> writeEmptyObject(const std::string &filepath) {
  std::ofstream output(filepath);
  if (!output.is_open()) {
    return "cannot open '" + filepath + "' for writing";
  }
  output << "{}\n";
  output.flush();
  if (!output) {
    output.close();
    return "cannot write '" + filepath + "'";
  }
  return std::nullopt;
}

} // namespace

int main(int argc, char *argv[]) {
  std::string input_path;
  std::string output_path = kDefaultOutputPath;
  std::string errors_path = kDefaultErrorsPath;
  bool have_input = false;

  for (int i = 1; i < argc; ++i) {
    const std::string argument = argv[i];
    if (argument == "--output" || argument == "-o") {
      if (i + 1 >= argc || argv[i + 1][0] == '\0') {
        printUsage(argv[0]);
        return tetris::ExitCode::kUsage;
      }
      output_path = argv[++i];
    } else if (argument == "--errors" || argument == "-e") {
      if (i + 1 >= argc || argv[i + 1][0] == '\0') {
        printUsage(argv[0]);
        return tetris::ExitCode::kUsage;
      }
      errors_path = argv[++i];
    } else if (!argument.empty() && argument[0] == '-') {
      printUsage(argv[0]);
      return tetris::ExitCode::kUsage;
    } else if (!have_input) {
      input_path = argument;
      have_input = true;
    } else {
      printUsage(argv[0]);
      return tetris::ExitCode::kUsage;
    }
  }

  if (!have_input) {
    printUsage(argv[0]);
    return tetris::ExitCode::kUsage;
  }

  nlohmann::json document;
  tetris::ValidationReport report =
      tetris::Verificator::loadAndValidate(input_path, document);

  std::optional<std::string> output_write_error;
  int exit_code = tetris::ExitCode::kOk;

  std::string copy_input = input_path;
  input_path.resize(input_path.size() - 5);

  if (!report.ok()) {
    // Входные данные невалидны: алгоритм не запускаем, output.json = {}.
    output_write_error = writeEmptyObject(input_path+"_"+output_path);
    exit_code = report.hasCode("E_FILE_OPEN") ? tetris::ExitCode::kNoInput
                                              : tetris::ExitCode::kInputInvalid;
  } else {
    try {
      tetris::DataBase db;
      tetris::Parser::parseJson(document, db);
      const bool fully_placed = tetris::plasment(db);

      // Считаем общее количество попарных связей в графе.
      size_t total_edges = 0;
      for (const auto &cell : db.cells) {
        total_edges += cell.neighbors.size();
      }
      total_edges /= 2; // Каждая связь учтена дважды (у обеих ячеек)

      std::cout << "[TetrIC] Successfully parsed JSON!\n"
                << "  Chip size:   " << db.design.chip_width << " x "
                << db.design.chip_height << "\n"
                << "  Rows count:  " << db.rows.size() << "\n"
                << "  Total cells: " << db.cells.size()
                << " (StdCells + Blockages + Pads)\n"
                << "  Total edges: " << total_edges
                << " (after net elimination)\n";

      // output.json пишется всегда: при сбое размещения — с частичным
      // результатом (у неразмещённых ячеек placed = false).
      try {
        tetris::Parser::writeFile((input_path+"_"+output_path), db);
      } catch (const std::exception &e) {
        output_write_error = e.what();
      }

      if (!fully_placed) {
        std::vector<std::string> unplaced;
        for (size_t id = 0; id < db.cells.size(); ++id) {
          const tetris::Cell &cell = db.cells[id];
          if (cell.isStdCell() && !cell.is_placed()) {
            unplaced.push_back(db.id_to_name[id]);
          }
        }

        tetris::Diagnostic diagnostic;
        diagnostic.severity = tetris::Severity::Error;
        diagnostic.code = "E_PLACEMENT_FAILED";
        diagnostic.stage = "placement";
        diagnostic.path = "cells";
        diagnostic.pointer = "/cells";
        diagnostic.message =
            "failed to place all standard cells; output contains a partial "
            "placement";
        diagnostic.actual = unplaced;
        report.add(std::move(diagnostic));
        report.sort();
        exit_code = tetris::ExitCode::kInputInvalid;
      }
    } catch (const std::exception &e) {
      tetris::Diagnostic diagnostic;
      diagnostic.severity = tetris::Severity::Error;
      diagnostic.code = "E_INTERNAL_PROCESS";
      diagnostic.stage = "internal";
      diagnostic.path = "$";
      diagnostic.pointer = "";
      diagnostic.message = e.what();
      report.add(std::move(diagnostic));
      report.sort();

      if (!output_write_error.has_value()) {
        output_write_error = writeEmptyObject(input_path+"_"+output_path);
      }
      exit_code = tetris::ExitCode::kInternal;
    }
  }

  if (exit_code != tetris::ExitCode::kOk || report.warningCount() > 0) {
    report.print(std::cerr);
  }

  // errors.json пишется последним, чтобы включить диагностику размещения.
  const auto errors_write_error =
      tetris::Verificator::writeReportJson(input_path+"_"+errors_path, report, copy_input);

  if (output_write_error.has_value()) {
    std::cerr << "Cannot write output.json: " << *output_write_error << "\n";
  }
  if (errors_write_error.has_value()) {
    std::cerr << "Cannot write errors.json: " << *errors_write_error << "\n";
  }
  if (output_write_error.has_value() || errors_write_error.has_value()) {
    return tetris::ExitCode::kCannotWrite;
  }

  return exit_code;
}
