/**
 * @file Verificator.cpp
 * @brief Реализация проверки входного JSON и записи errors.json.
 *
 * Валидатор не бросает исключения на ошибках данных. Каждая проверка
 * добавляет диагностику в ValidationReport и продолжает работу, поэтому отчёт
 * содержит все найденные проблемы, а не только первую.
 */

#include "Verificator.hpp"

#include "DataBase.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <optional>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace tetris {
namespace {

using json = nlohmann::json;
namespace fs = std::filesystem;

constexpr int64_t kInt16Min = std::numeric_limits<int16_t>::min();
constexpr int64_t kInt16Max = std::numeric_limits<int16_t>::max();
constexpr int64_t kInt32Min = std::numeric_limits<int32_t>::min();
constexpr int64_t kInt32Max = std::numeric_limits<int32_t>::max();
constexpr int64_t kUint32Max = std::numeric_limits<uint32_t>::max();
constexpr size_t kMaxCellTypes = 1024;

std::string fieldPath(const std::string &base, const char *field) {
  if (base.empty()) {
    return field;
  }
  return base + "." + field;
}

std::string fieldPointer(const std::string &base, const char *field) {
  return base + "/" + field;
}

std::string indexPath(const std::string &base, size_t index) {
  return base + "[" + std::to_string(index) + "]";
}

std::string indexPointer(const std::string &base, size_t index) {
  return base + "/" + std::to_string(index);
}

class Checker {
public:
  explicit Checker(ValidationReport &report) : report_(report) {}

  void add(Severity severity, std::string code, std::string path,
           std::string pointer, std::string message,
           json actual = json{}, json expected = json{}) {
    report_.add(Diagnostic{severity, std::move(code), std::move(path),
                           std::move(pointer), std::move(message),
                           std::move(actual), std::move(expected)});
  }

  void error(std::string code, std::string path, std::string pointer,
             std::string message, json actual = json{},
             json expected = json{}) {
    add(Severity::Error, std::move(code), std::move(path), std::move(pointer),
        std::move(message), std::move(actual), std::move(expected));
  }

  void warning(std::string code, std::string path, std::string pointer,
               std::string message, json actual = json{},
               json expected = json{}) {
    add(Severity::Warning, std::move(code), std::move(path),
        std::move(pointer), std::move(message), std::move(actual),
        std::move(expected));
  }

  bool isObject(const json &value, const std::string &path,
                const std::string &pointer) {
    if (value.is_object()) {
      return true;
    }
    error("E_TYPE_OBJECT", path, pointer, "expected a JSON object", value,
          json("object"));
    return false;
  }

  bool isArray(const json &value, const std::string &path,
               const std::string &pointer) {
    if (value.is_array()) {
      return true;
    }
    error("E_TYPE_ARRAY", path, pointer, "expected a JSON array", value,
          json("array"));
    return false;
  }

  bool getString(const json &object, const char *key, const std::string &path,
                 const std::string &pointer, std::string &out, bool required,
                 const std::string &default_value, bool allow_empty = false) {
    const std::string key_path = fieldPath(path, key);
    const std::string key_pointer = fieldPointer(pointer, key);

    auto it = object.find(key);
    if (it == object.end()) {
      out = default_value;
      if (required) {
        error("E_REQUIRED", key_path, key_pointer, "missing required field",
              json{}, json(key));
        return false;
      }
      return true;
    }

    if (!it->is_string()) {
      out = default_value;
      error("E_TYPE_STRING", key_path, key_pointer, "expected a string", *it,
            json("string"));
      return false;
    }

    out = it->get<std::string>();
    if (!allow_empty && out.empty()) {
      error("E_EMPTY_STRING", key_path, key_pointer, "must not be empty", *it,
            json("non-empty string"));
      return false;
    }
    return true;
  }

  bool getBool(const json &object, const char *key, const std::string &path,
               const std::string &pointer, bool &out, bool required,
               bool default_value) {
    const std::string key_path = fieldPath(path, key);
    const std::string key_pointer = fieldPointer(pointer, key);

    auto it = object.find(key);
    if (it == object.end()) {
      out = default_value;
      if (required) {
        error("E_REQUIRED", key_path, key_pointer, "missing required field",
              json{}, json(key));
        return false;
      }
      return true;
    }

    if (!it->is_boolean()) {
      out = default_value;
      error("E_TYPE_BOOLEAN", key_path, key_pointer, "expected a boolean", *it,
            json("boolean"));
      return false;
    }

    out = it->get<bool>();
    return true;
  }

  bool getInt(const json &object, const char *key, const std::string &path,
              const std::string &pointer, int64_t &out, bool required,
              int64_t default_value, int64_t min_value, int64_t max_value) {
    const std::string key_path = fieldPath(path, key);
    const std::string key_pointer = fieldPointer(pointer, key);
    const json expected_range = {{"min", min_value}, {"max", max_value}};

    auto it = object.find(key);
    if (it == object.end()) {
      out = default_value;
      if (required) {
        error("E_REQUIRED", key_path, key_pointer, "missing required field",
              json{}, json(key));
        return false;
      }
      return true;
    }

    const json &value = *it;
    if (value.is_boolean() || !value.is_number()) {
      out = default_value;
      error("E_TYPE_NUMBER", key_path, key_pointer, "expected a number", value,
            json("number"));
      return false;
    }

    if (value.is_number_float()) {
      const double as_double = value.get<double>();
      if (!std::isfinite(as_double)) {
        out = default_value;
        error("E_NUMBER_NOT_FINITE", key_path, key_pointer,
              "number must be finite", value, json("finite number"));
        return false;
      }
      if (std::floor(as_double) != as_double) {
        out = default_value;
        error("E_NUMBER_FRACTIONAL", key_path, key_pointer,
              "number must be an integer", value, json("integer"));
        return false;
      }
      if (as_double < static_cast<double>(min_value) ||
          as_double > static_cast<double>(max_value)) {
        if (as_double >= static_cast<double>(std::numeric_limits<int64_t>::min()) &&
            as_double <= static_cast<double>(std::numeric_limits<int64_t>::max())) {
          out = static_cast<int64_t>(as_double);
        } else {
          out = default_value;
        }
        error("E_NUMBER_RANGE", key_path, key_pointer,
              "number is out of the allowed range", value, expected_range);
        return false;
      }
      out = static_cast<int64_t>(as_double);
      return true;
    }

    if (value.is_number_unsigned()) {
      const uint64_t as_unsigned = value.get<uint64_t>();
      if (as_unsigned > static_cast<uint64_t>(max_value)) {
        out = (as_unsigned <=
               static_cast<uint64_t>(std::numeric_limits<int64_t>::max()))
                  ? static_cast<int64_t>(as_unsigned)
                  : default_value;
        error("E_NUMBER_RANGE", key_path, key_pointer,
              "number is out of the allowed range", value, expected_range);
        return false;
      }
      out = static_cast<int64_t>(as_unsigned);
    } else {
      out = value.get<int64_t>();
    }

    if (out < min_value || out > max_value) {
      error("E_NUMBER_RANGE", key_path, key_pointer,
            "number is out of the allowed range", value, expected_range);
      return false;
    }
    return true;
  }

  bool getDouble(const json &object, const char *key, const std::string &path,
                 const std::string &pointer, double &out, bool required,
                 double default_value) {
    const std::string key_path = fieldPath(path, key);
    const std::string key_pointer = fieldPointer(pointer, key);

    auto it = object.find(key);
    if (it == object.end()) {
      out = default_value;
      if (required) {
        error("E_REQUIRED", key_path, key_pointer, "missing required field",
              json{}, json(key));
        return false;
      }
      return true;
    }

    if (it->is_boolean() || !it->is_number()) {
      out = default_value;
      error("E_TYPE_NUMBER", key_path, key_pointer, "expected a number", *it,
            json("number"));
      return false;
    }

    const double value = it->get<double>();
    if (!std::isfinite(value)) {
      out = default_value;
      error("E_NUMBER_NOT_FINITE", key_path, key_pointer,
            "number must be finite", *it, json("finite number"));
      return false;
    }

    out = value;
    return true;
  }

private:
  ValidationReport &report_;
};

class Registry {
public:
  bool add(const std::string &id, const std::string &path,
           const std::string &pointer, Checker &checker) {
    if (id.empty()) {
      return false;
    }
    auto it = first_.find(id);
    if (it != first_.end()) {
      checker.error("E_DUPLICATE_ID", path, pointer,
                    "Duplicate object id '" + id +
                        "'; first defined at " + it->second.first,
                    json(id), json(it->second.first));
      return false;
    }
    first_.emplace(id, std::make_pair(path, pointer));
    return true;
  }

private:
  std::unordered_map<std::string, std::pair<std::string, std::string>> first_;
};

struct DesignValues {
  int64_t chip_width{0};
  int64_t chip_height{0};
  int64_t row_height{0};
  int64_t row_spacing{0};
  int64_t grid_size{1};
  int64_t left_boundary{0};
  int64_t right_boundary{0};
  int64_t bottom_boundary{0};
  int64_t top_boundary{0};
};

struct ParamValues {
  std::string ordering_strategy{"connectivity"};
  std::string cost_function{"skyline_height"};
  int64_t site_width{1};
  bool rotation_allowed{false};
  bool allow_multistory{false};
  double gap_penalty{0.1};
  double boundary_penalty{0.05};
  uint32_t seed{42};
};

struct RectInfo {
  std::string id;
  std::string path;
  std::string pointer;
  int64_t x{0};
  int64_t y{0};
  int64_t width{0};
  int64_t height{0};

  bool hasArea() const noexcept { return width > 0 && height > 0; }
};

struct RowInfo {
  std::string id;
  std::string path;
  std::string pointer;
  int64_t y{0};
  int64_t height{0};
  int64_t width{0};
  bool available{true};
  bool geometry_valid{false};
};

struct RowsResult {
  std::vector<RowInfo> rows;
  int64_t max_height{0};
};

struct CellInfo {
  std::string id;
  std::string path;
  std::string pointer;
  std::string type;
  int64_t x{0};
  int64_t y{0};
  int64_t width{0};
  int64_t height{0};
  int64_t priority{0};
  bool placed{false};
  bool has_position{false};
  bool dims_valid{false};
};

DesignValues validateDesign(const json &root, Checker &checker) {
  DesignValues design;

  auto design_it = root.find("design");
  if (design_it == root.end()) {
    checker.error("E_DESIGN_MISSING", "design", "/design",
                  "missing required 'design' object");
    return design;
  }
  if (!checker.isObject(*design_it, "design", "/design")) {
    return design;
  }

  const json &j = *design_it;
  const bool chip_width_ok =
      checker.getInt(j, "chip_width", "design", "/design", design.chip_width,
                     true, 0, kInt32Min, kInt32Max);
  const bool chip_height_ok =
      checker.getInt(j, "chip_height", "design", "/design", design.chip_height,
                     true, 0, kInt32Min, kInt32Max);
  const bool row_height_ok =
      checker.getInt(j, "row_height", "design", "/design", design.row_height,
                     true, 0, kInt32Min, kInt32Max);
  const bool row_spacing_ok =
      checker.getInt(j, "row_spacing", "design", "/design", design.row_spacing,
                     false, 0, kInt32Min, kInt32Max);
  const bool grid_size_ok =
      checker.getInt(j, "grid_size", "design", "/design", design.grid_size,
                     false, 1, kInt32Min, kInt32Max);
  const bool left_ok = checker.getInt(
      j, "left_boundary", "design", "/design", design.left_boundary, false, 0,
      kInt32Min, kInt32Max);
  const bool bottom_ok = checker.getInt(
      j, "bottom_boundary", "design", "/design", design.bottom_boundary, false,
      0, kInt32Min, kInt32Max);
  const bool right_ok =
      checker.getInt(j, "right_boundary", "design", "/design",
                     design.right_boundary, false, design.chip_width,
                     kInt32Min, kInt32Max);
  const bool top_ok = checker.getInt(j, "top_boundary", "design", "/design",
                                     design.top_boundary, false,
                                     design.chip_height, kInt32Min, kInt32Max);

  if (chip_width_ok && design.chip_width <= 0) {
    checker.error("E_DESIGN_NONPOSITIVE_CHIP_WIDTH", "design.chip_width",
                  "/design/chip_width", "chip_width must be greater than zero",
                  json(design.chip_width), json("> 0"));
  }
  if (chip_height_ok && design.chip_height <= 0) {
    checker.error("E_DESIGN_NONPOSITIVE_CHIP_HEIGHT", "design.chip_height",
                  "/design/chip_height",
                  "chip_height must be greater than zero",
                  json(design.chip_height), json("> 0"));
  }
  if (row_height_ok && design.row_height <= 0) {
    checker.error("E_DESIGN_NONPOSITIVE_ROW_HEIGHT", "design.row_height",
                  "/design/row_height",
                  "row_height must be greater than zero",
                  json(design.row_height), json("> 0"));
  }
  if (row_spacing_ok && design.row_spacing < 0) {
    checker.error("E_DESIGN_NEGATIVE_ROW_SPACING", "design.row_spacing",
                  "/design/row_spacing", "row_spacing must be >= 0",
                  json(design.row_spacing), json(">= 0"));
  }
  if (grid_size_ok && design.grid_size <= 0) {
    checker.error("E_DESIGN_NONPOSITIVE_GRID_SIZE", "design.grid_size",
                  "/design/grid_size", "grid_size must be greater than zero",
                  json(design.grid_size), json("> 0"));
  }

  if (left_ok && design.left_boundary < 0) {
    checker.error("E_DESIGN_NEGATIVE_LEFT_BOUNDARY", "design.left_boundary",
                  "/design/left_boundary", "left_boundary must be >= 0",
                  json(design.left_boundary), json(">= 0"));
  }
  if (bottom_ok && design.bottom_boundary < 0) {
    checker.error("E_DESIGN_NEGATIVE_BOTTOM_BOUNDARY",
                  "design.bottom_boundary", "/design/bottom_boundary",
                  "bottom_boundary must be >= 0",
                  json(design.bottom_boundary), json(">= 0"));
  }
  if (right_ok && chip_width_ok &&
      design.right_boundary > design.chip_width) {
    checker.error("E_DESIGN_RIGHT_BOUNDARY_OUT_OF_CHIP",
                  "design.right_boundary", "/design/right_boundary",
                  "right_boundary must not exceed chip_width",
                  json(design.right_boundary), json(design.chip_width));
  }
  if (top_ok && chip_height_ok &&
      design.top_boundary > design.chip_height) {
    checker.error("E_DESIGN_TOP_BOUNDARY_OUT_OF_CHIP",
                  "design.top_boundary", "/design/top_boundary",
                  "top_boundary must not exceed chip_height",
                  json(design.top_boundary), json(design.chip_height));
  }
  if (left_ok && right_ok && chip_width_ok && design.chip_width > 0 &&
      design.left_boundary >= design.right_boundary) {
    checker.error("E_DESIGN_BOUNDARY_ORDER", "design",
                  "/design/left_boundary",
                  "left_boundary must be less than right_boundary",
                  json({{"left", design.left_boundary},
                        {"right", design.right_boundary}}),
                  json("left < right"));
  }
  if (bottom_ok && top_ok && chip_height_ok && design.chip_height > 0 &&
      design.bottom_boundary >= design.top_boundary) {
    checker.error("E_DESIGN_BOUNDARY_ORDER", "design",
                  "/design/bottom_boundary",
                  "bottom_boundary must be less than top_boundary",
                  json({{"bottom", design.bottom_boundary},
                        {"top", design.top_boundary}}),
                  json("bottom < top"));
  }

  return design;
}

ParamValues validateParams(const json &root, const DesignValues &design,
                           Checker &checker) {
  ParamValues params;
  params.site_width = design.grid_size > 0 ? design.grid_size : 1;

  auto params_it = root.find("tetris_params");
  if (params_it == root.end()) {
    return params;
  }
  if (!checker.isObject(*params_it, "tetris_params", "/tetris_params")) {
    return params;
  }

  const json &j = *params_it;
  checker.getString(j, "ordering_strategy", "tetris_params", "/tetris_params",
                    params.ordering_strategy, false, "connectivity");
  checker.getString(j, "cost_function", "tetris_params", "/tetris_params",
                    params.cost_function, false, "skyline_height");
  checker.getInt(j, "site_width", "tetris_params", "/tetris_params",
                 params.site_width, false, params.site_width, kInt32Min,
                 kInt32Max);
  checker.getBool(j, "rotation_allowed", "tetris_params", "/tetris_params",
                  params.rotation_allowed, false, false);
  checker.getBool(j, "allow_multistory", "tetris_params", "/tetris_params",
                  params.allow_multistory, false, false);
  checker.getDouble(j, "gap_penalty", "tetris_params", "/tetris_params",
                    params.gap_penalty, false, 0.1);
  checker.getDouble(j, "boundary_penalty", "tetris_params", "/tetris_params",
                    params.boundary_penalty, false, 0.05);

  int64_t seed = 42;
  checker.getInt(j, "seed", "tetris_params", "/tetris_params", seed, false, 42,
                 0, kUint32Max);
  if (seed >= 0 && seed <= kUint32Max) {
    params.seed = static_cast<uint32_t>(seed);
  }

  if (params.ordering_strategy != "connectivity" &&
      params.ordering_strategy != "priority" &&
      params.ordering_strategy != "width_desc" &&
      params.ordering_strategy != "width_asc" &&
      params.ordering_strategy != "random") {
    checker.error("E_PARAM_UNKNOWN_ORDERING_STRATEGY",
                  "tetris_params.ordering_strategy",
                  "/tetris_params/ordering_strategy",
                  "unknown ordering_strategy", json(params.ordering_strategy),
                  json({"connectivity", "priority", "width_desc", "width_asc",
                        "random"}));
  }

  if (params.cost_function != "skyline_height" &&
      params.cost_function != "skyline_area" && params.cost_function != "hpwl" &&
      params.cost_function != "combined") {
    checker.error("E_PARAM_UNKNOWN_COST_FUNCTION",
                  "tetris_params.cost_function",
                  "/tetris_params/cost_function",
                  "unknown cost_function", json(params.cost_function),
                   json({"skyline_height", "skyline_area", "hpwl", "combined"}));
  }

  if (params.site_width <= 0) {
    checker.error("E_PARAM_NONPOSITIVE_SITE_WIDTH",
                  "tetris_params.site_width", "/tetris_params/site_width",
                  "site_width must be greater than zero",
                  json(params.site_width), json("> 0"));
  } else if (design.chip_width > 0 && params.site_width > design.chip_width) {
    checker.warning("W_PARAM_SITE_WIDTH_LARGER_THAN_CHIP",
                    "tetris_params.site_width", "/tetris_params/site_width",
                    "site_width is larger than chip_width",
                    json(params.site_width), json("<=" + std::to_string(design.chip_width)));
  }

  if (params.gap_penalty < 0.0) {
    checker.error("E_PARAM_NEGATIVE_GAP_PENALTY",
                  "tetris_params.gap_penalty", "/tetris_params/gap_penalty",
                  "gap_penalty must be >= 0", json(params.gap_penalty),
                  json(">= 0"));
  }
  if (params.boundary_penalty < 0.0) {
    checker.error("E_PARAM_NEGATIVE_BOUNDARY_PENALTY",
                  "tetris_params.boundary_penalty",
                  "/tetris_params/boundary_penalty",
                  "boundary_penalty must be >= 0",
                  json(params.boundary_penalty), json(">= 0"));
  }

  return params;
}

RowsResult validateRows(const json &root, const DesignValues &design,
                        Checker &checker) {
  RowsResult result;
  result.max_height = design.row_height > 0 ? design.row_height : 0;

  auto rows_it = root.find("rows");
  const bool rows_present = rows_it != root.end();
  bool explicit_rows = false;

  if (rows_present) {
    if (!checker.isArray(*rows_it, "rows", "/rows")) {
      rows_it = root.end();
    } else if (!rows_it->empty()) {
      explicit_rows = true;
    }
  }

  if (explicit_rows) {
    std::unordered_map<std::string, std::string> first_row_id;
    bool any_available = false;

    for (size_t i = 0; i < rows_it->size(); ++i) {
      const json &j = (*rows_it)[i];
      const std::string path = indexPath("rows", i);
      const std::string pointer = indexPointer("/rows", i);

      if (!checker.isObject(j, path, pointer)) {
        continue;
      }

      RowInfo row;
      row.path = path;
      row.pointer = pointer;
      checker.getString(j, "id", path, pointer, row.id, true, "");
      const bool y_ok = checker.getInt(j, "y", path, pointer, row.y, true, 0,
                                       kInt32Min, kInt32Max);
      const bool height_ok = checker.getInt(
          j, "height", path, pointer, row.height, false, design.row_height,
          kInt32Min, kInt32Max);
      const bool width_ok = checker.getInt(
          j, "width", path, pointer, row.width, false, design.chip_width,
          kInt32Min, kInt32Max);
      checker.getBool(j, "available", path, pointer, row.available, false,
                      true);

      if (!row.id.empty()) {
        auto inserted = first_row_id.emplace(row.id, path);
        if (!inserted.second) {
          checker.error("E_ROW_DUPLICATE_ID", fieldPath(path, "id"),
                        fieldPointer(pointer, "id"),
                        "Duplicate row id '" + row.id +
                            "'; first defined at " + inserted.first->second,
                        json(row.id), json(inserted.first->second));
        }
      }

      if (height_ok && row.height <= 0) {
        checker.error("E_ROW_NONPOSITIVE_HEIGHT", fieldPath(path, "height"),
                      fieldPointer(pointer, "height"),
                      "row height must be greater than zero",
                      json(row.height), json("> 0"));
      }
      if (width_ok && row.width <= 0) {
        checker.error("E_ROW_NONPOSITIVE_WIDTH", fieldPath(path, "width"),
                      fieldPointer(pointer, "width"),
                      "row width must be greater than zero", json(row.width),
                      json("> 0"));
      }
      if (y_ok && row.y < 0) {
        checker.error("E_ROW_NEGATIVE_Y", fieldPath(path, "y"),
                      fieldPointer(pointer, "y"), "row y must be >= 0",
                      json(row.y), json(">= 0"));
      }
      if (y_ok && height_ok && design.chip_height > 0 &&
          row.y + row.height > design.chip_height) {
        checker.error("E_ROW_OUT_OF_CHIP", path, pointer,
                      "row extends beyond chip_height",
                      json({{"y", row.y}, {"height", row.height}}),
                      json(design.chip_height));
      }
      if (width_ok && design.chip_width > 0 &&
          row.width > design.chip_width) {
        checker.error("E_ROW_WIDTH_OUT_OF_CHIP", fieldPath(path, "width"),
                      fieldPointer(pointer, "width"),
                      "row width exceeds chip_width", json(row.width),
                      json(design.chip_width));
      }

      row.geometry_valid =
          y_ok && height_ok && width_ok && row.height > 0 && row.width > 0 &&
          row.y >= 0 &&
          (design.chip_height <= 0 ||
           row.y + row.height <= design.chip_height) &&
          (design.chip_width <= 0 || row.width <= design.chip_width);

      if (row.available) {
        any_available = true;
      }
      if (height_ok && row.height > 0) {
        result.max_height = std::max(result.max_height, row.height);
      }
      result.rows.push_back(std::move(row));
    }

    if (!any_available) {
      checker.error("E_NO_AVAILABLE_ROWS", "rows", "/rows",
                    "at least one row must be available");
    }

    std::vector<RowInfo *> sorted_rows;
    sorted_rows.reserve(result.rows.size());
    for (auto &row : result.rows) {
      if (row.geometry_valid) {
        sorted_rows.push_back(&row);
      }
    }
    std::sort(sorted_rows.begin(), sorted_rows.end(),
              [](const RowInfo *a, const RowInfo *b) { return a->y < b->y; });

    RowInfo *previous = nullptr;
    int64_t previous_end = 0;
    for (RowInfo *row : sorted_rows) {
      const int64_t row_end = row->y + row->height;
      if (previous != nullptr && row->y < previous_end) {
        checker.error("E_ROW_OVERLAP", row->path, row->pointer,
                      "Row '" + row->id + "' overlaps row '" + previous->id +
                          "'",
                      json({{"y", row->y}, {"height", row->height}}),
                      json({{"previous_y", previous->y},
                            {"previous_height", previous->height}}));
      }
      if (previous == nullptr || row_end > previous_end) {
        previous = row;
        previous_end = row_end;
      }
    }
    return result;
  }

  // rows отсутствует или пуст: DataBase сгенерирует строки автоматически.
  // Если row_height/row_spacing некорректны, соответствующая диагностика уже
  // добавлена в validateDesign; не порождаем из неё вторичную ошибку.
  const int64_t step = design.row_height + design.row_spacing;
  if (design.row_height <= 0 || design.row_spacing < 0 || step <= 0) {
    return result;
  }

  int64_t row_index = 0;
  for (int64_t y = design.bottom_boundary;
       y + design.row_height <= design.top_boundary; y += step) {
    RowInfo row;
    row.id = "R" + std::to_string(row_index + 1);
    row.y = y;
    row.height = design.row_height;
    row.width = design.chip_width;
    row.available = true;
    row.geometry_valid = design.chip_width > 0;
    result.rows.push_back(std::move(row));
    ++row_index;
    if (row_index > 1000000) {
      break;
    }
  }

  if (result.rows.empty()) {
    checker.error("E_NO_ROWS", "rows", "/rows",
                  "no rows can be generated for the given design",
                  json({{"bottom", design.bottom_boundary},
                        {"top", design.top_boundary},
                        {"row_height", design.row_height}}),
                  json("at least one row"));
  }

  return result;
}

std::vector<RectInfo> validateBlockages(const json &root,
                                        const DesignValues &design,
                                        Checker &checker, Registry &registry) {
  std::vector<RectInfo> blockages;

  auto it = root.find("blockages");
  if (it == root.end()) {
    return blockages;
  }
  if (!checker.isArray(*it, "blockages", "/blockages")) {
    return blockages;
  }

  for (size_t i = 0; i < it->size(); ++i) {
    const json &j = (*it)[i];
    const std::string path = indexPath("blockages", i);
    const std::string pointer = indexPointer("/blockages", i);

    if (!checker.isObject(j, path, pointer)) {
      continue;
    }

    RectInfo blockage;
    blockage.path = path;
    blockage.pointer = pointer;

    checker.getString(j, "id", path, pointer, blockage.id, true, "");
    const bool x_ok = checker.getInt(j, "x", path, pointer, blockage.x, true, 0,
                                     kInt32Min, kInt32Max);
    const bool y_ok = checker.getInt(j, "y", path, pointer, blockage.y, true, 0,
                                     kInt32Min, kInt32Max);
    const bool width_ok = checker.getInt(
        j, "width", path, pointer, blockage.width, true, 0, kInt16Min,
        kInt16Max);
    const bool height_ok = checker.getInt(
        j, "height", path, pointer, blockage.height, true, 0, kInt16Min,
        kInt16Max);

    if (!blockage.id.empty()) {
      registry.add(blockage.id, fieldPath(path, "id"),
                   fieldPointer(pointer, "id"), checker);
    }

    if (width_ok && blockage.width <= 0) {
      checker.error("E_BLOCKAGE_NONPOSITIVE_WIDTH",
                    fieldPath(path, "width"),
                    fieldPointer(pointer, "width"),
                    "blockage width must be greater than zero",
                    json(blockage.width), json("> 0"));
    }
    if (height_ok && blockage.height <= 0) {
      checker.error("E_BLOCKAGE_NONPOSITIVE_HEIGHT",
                    fieldPath(path, "height"),
                    fieldPointer(pointer, "height"),
                    "blockage height must be greater than zero",
                    json(blockage.height), json("> 0"));
    }
    if (x_ok && y_ok && width_ok && height_ok &&
        (blockage.x < 0 || blockage.y < 0 ||
         (design.chip_width > 0 &&
          blockage.x + blockage.width > design.chip_width) ||
         (design.chip_height > 0 &&
          blockage.y + blockage.height > design.chip_height))) {
      checker.error("E_BLOCKAGE_OUT_OF_BOUNDS", path, pointer,
                    "blockage is outside chip bounds",
                    json({{"x", blockage.x},
                          {"y", blockage.y},
                          {"width", blockage.width},
                          {"height", blockage.height}}),
                    json({{"chip_width", design.chip_width},
                          {"chip_height", design.chip_height}}));
    }

    blockages.push_back(std::move(blockage));
  }

  return blockages;
}

std::vector<RectInfo> validatePads(const json &root,
                                   const DesignValues &design,
                                   Checker &checker, Registry &registry,
                                   std::unordered_set<std::string> &pad_ids) {
  std::vector<RectInfo> pads;

  auto it = root.find("pad_locations");
  if (it == root.end()) {
    return pads;
  }
  if (!checker.isArray(*it, "pad_locations", "/pad_locations")) {
    return pads;
  }

  for (size_t i = 0; i < it->size(); ++i) {
    const json &j = (*it)[i];
    const std::string path = indexPath("pad_locations", i);
    const std::string pointer = indexPointer("/pad_locations", i);

    if (!checker.isObject(j, path, pointer)) {
      continue;
    }

    RectInfo pad;
    pad.path = path;
    pad.pointer = pointer;

    checker.getString(j, "id", path, pointer, pad.id, true, "");
    const bool x_ok = checker.getInt(j, "x", path, pointer, pad.x, true, 0,
                                     kInt32Min, kInt32Max);
    const bool y_ok = checker.getInt(j, "y", path, pointer, pad.y, true, 0,
                                     kInt32Min, kInt32Max);
    const bool width_ok = checker.getInt(j, "width", path, pointer, pad.width,
                                         false, 0, kInt16Min, kInt16Max);
    const bool height_ok = checker.getInt(j, "height", path, pointer, pad.height,
                                          false, 0, kInt16Min, kInt16Max);

    if (!pad.id.empty()) {
      registry.add(pad.id, fieldPath(path, "id"), fieldPointer(pointer, "id"),
                   checker);
      pad_ids.insert(pad.id);
    }

    if (width_ok && pad.width < 0) {
      checker.error("E_PAD_NEGATIVE_WIDTH", fieldPath(path, "width"),
                    fieldPointer(pointer, "width"),
                    "pad width must be >= 0", json(pad.width), json(">= 0"));
    }
    if (height_ok && pad.height < 0) {
      checker.error("E_PAD_NEGATIVE_HEIGHT", fieldPath(path, "height"),
                    fieldPointer(pointer, "height"),
                    "pad height must be >= 0", json(pad.height), json(">= 0"));
    }
    if (x_ok && y_ok && width_ok && height_ok &&
        (pad.x < 0 || pad.y < 0 ||
         (design.chip_width > 0 && pad.x > design.chip_width) ||
         (design.chip_height > 0 && pad.y > design.chip_height) ||
         (pad.width > 0 && design.chip_width > 0 &&
          pad.x + pad.width > design.chip_width) ||
         (pad.height > 0 && design.chip_height > 0 &&
          pad.y + pad.height > design.chip_height))) {
      checker.error("E_PAD_OUT_OF_BOUNDS", path, pointer,
                    "pad is outside chip bounds",
                    json({{"x", pad.x},
                          {"y", pad.y},
                          {"width", pad.width},
                          {"height", pad.height}}),
                    json({{"chip_width", design.chip_width},
                          {"chip_height", design.chip_height}}));
    }

    pads.push_back(std::move(pad));
  }

  return pads;
}

std::vector<CellInfo>
validateCells(const json &root, const DesignValues &design, Checker &checker,
              Registry &registry, std::unordered_set<std::string> &cell_ids,
              std::vector<RectInfo> &placed_rects,
              std::unordered_set<std::string> &types) {
  std::vector<CellInfo> cells;

  auto it = root.find("cells");
  if (it == root.end()) {
    checker.error("E_CELLS_MISSING", "cells", "/cells",
                  "missing required 'cells' array");
    return cells;
  }
  if (!checker.isArray(*it, "cells", "/cells")) {
    return cells;
  }
  if (it->empty()) {
    checker.error("E_CELLS_EMPTY", "cells", "/cells",
                  "'cells' array must not be empty");
    return cells;
  }

  for (size_t i = 0; i < it->size(); ++i) {
    const json &j = (*it)[i];
    const std::string path = indexPath("cells", i);
    const std::string pointer = indexPointer("/cells", i);

    if (!checker.isObject(j, path, pointer)) {
      continue;
    }

    CellInfo cell;
    cell.path = path;
    cell.pointer = pointer;

    checker.getString(j, "id", path, pointer, cell.id, true, "");
    const bool width_ok = checker.getInt(
        j, "width", path, pointer, cell.width, true, 0, kInt16Min, kInt16Max);
    const bool height_ok = checker.getInt(
        j, "height", path, pointer, cell.height, true, 0, kInt16Min, kInt16Max);
    checker.getInt(j, "priority", path, pointer, cell.priority, false, 0,
                   kInt16Min, kInt16Max);
    checker.getString(j, "type", path, pointer, cell.type, false, "STD");
    if (cell.type.empty()) {
      cell.type = "STD";
    }
    types.insert(cell.type);

    bool placed = false;
    checker.getBool(j, "placed", path, pointer, placed, false, false);
    cell.placed = placed;

    const bool has_x = j.contains("x");
    const bool has_y = j.contains("y");
    int64_t x = 0;
    int64_t y = 0;
    const bool x_ok =
        checker.getInt(j, "x", path, pointer, x, false, 0, kInt32Min, kInt32Max);
    const bool y_ok =
        checker.getInt(j, "y", path, pointer, y, false, 0, kInt32Min, kInt32Max);
    cell.x = x;
    cell.y = y;
    cell.has_position = has_x && has_y;

    if (!cell.id.empty()) {
      registry.add(cell.id, fieldPath(path, "id"),
                   fieldPointer(pointer, "id"), checker);
      cell_ids.insert(cell.id);
    }

    cell.dims_valid = width_ok && height_ok && cell.width > 0 && cell.height > 0;

    if (width_ok && cell.width <= 0) {
      checker.error("E_CELL_NONPOSITIVE_WIDTH", fieldPath(path, "width"),
                    fieldPointer(pointer, "width"),
                    "cell width must be greater than zero", json(cell.width),
                    json("> 0"));
    }
    if (height_ok && cell.height <= 0) {
      checker.error("E_CELL_NONPOSITIVE_HEIGHT", fieldPath(path, "height"),
                    fieldPointer(pointer, "height"),
                    "cell height must be greater than zero", json(cell.height),
                    json("> 0"));
    }

    if (has_x != has_y) {
      checker.error("E_CELL_PARTIAL_POSITION", path, pointer,
                    "cell must define both x and y, or neither",
                    json({{"has_x", has_x}, {"has_y", has_y}}),
                    json("x and y together"));
    }

    if (cell.placed) {
      if (!has_x || !has_y) {
        checker.error("E_CELL_PLACED_WITHOUT_POSITION", path, pointer,
                      "placed cell must define both x and y", json(true),
                      json("x and y"));
      } else {
        if (cell.dims_valid && x_ok && y_ok &&
            (x < 0 || y < 0 ||
             (design.chip_width > 0 && x + cell.width > design.chip_width) ||
             (design.chip_height > 0 &&
              y + cell.height > design.chip_height))) {
          checker.error("E_CELL_OUT_OF_BOUNDS", path, pointer,
                        "placed cell is outside chip bounds",
                        json({{"x", x},
                              {"y", y},
                              {"width", cell.width},
                              {"height", cell.height}}),
                        json({{"chip_width", design.chip_width},
                              {"chip_height", design.chip_height}}));
        }
        if (cell.dims_valid && x_ok && y_ok) {
          RectInfo rect;
          rect.id = cell.id;
          rect.path = path;
          rect.pointer = pointer;
          rect.x = x;
          rect.y = y;
          rect.width = cell.width;
          rect.height = cell.height;
          placed_rects.push_back(std::move(rect));
        }
      }
    } else if (has_x || has_y) {
      checker.warning("W_PLACED_INCONSISTENT", path, pointer,
                      "cell has coordinates but is not marked as placed; "
                      "coordinates are ignored",
                      json({{"placed", cell.placed},
                            {"has_x", has_x},
                            {"has_y", has_y}}),
                      json("placed: true or no coordinates"));
    }

    cells.push_back(std::move(cell));
  }

  if (types.size() > kMaxCellTypes) {
    checker.error("E_TOO_MANY_CELL_TYPES", "cells", "/cells",
                  "too many distinct cell types (limit is 1024)",
                  json(types.size()), json(kMaxCellTypes));
  }

  return cells;
}

bool overlaps(const RectInfo &a, const RectInfo &b) {
  if (!a.hasArea() || !b.hasArea()) {
    return false;
  }
  return a.x < b.x + b.width && a.x + a.width > b.x && a.y < b.y + b.height &&
         a.y + a.height > b.y;
}

void checkFixedOverlaps(const std::vector<RectInfo> &blockages,
                        const std::vector<RectInfo> &pads, Checker &checker) {
  for (size_t i = 0; i < blockages.size(); ++i) {
    for (size_t j = i + 1; j < blockages.size(); ++j) {
      if (overlaps(blockages[i], blockages[j])) {
        checker.error("E_BLOCKAGE_OVERLAP", blockages[j].path,
                      blockages[j].pointer,
                      "Blockage '" + blockages[j].id + "' overlaps blockage '" +
                          blockages[i].id + "'",
                      json(blockages[j].id), json(blockages[i].id));
      }
    }
  }

  for (const auto &blockage : blockages) {
    for (const auto &pad : pads) {
      if (overlaps(blockage, pad)) {
        checker.error("E_BLOCKAGE_PAD_OVERLAP", pad.path, pad.pointer,
                      "Pad '" + pad.id + "' overlaps blockage '" + blockage.id +
                          "'",
                      json(pad.id), json(blockage.id));
      }
    }
  }

  for (size_t i = 0; i < pads.size(); ++i) {
    for (size_t j = i + 1; j < pads.size(); ++j) {
      if (overlaps(pads[i], pads[j])) {
        checker.warning("W_PAD_OVERLAP", pads[j].path, pads[j].pointer,
                        "Pad '" + pads[j].id + "' overlaps pad '" + pads[i].id +
                            "'",
                        json(pads[j].id), json(pads[i].id));
      }
    }
  }
}

void checkPlacedOverlaps(const std::vector<RectInfo> &placed,
                         const std::vector<RectInfo> &blockages,
                         const std::vector<RectInfo> &pads, Checker &checker) {
  for (const auto &cell : placed) {
    for (const auto &blockage : blockages) {
      if (overlaps(cell, blockage)) {
        checker.error("E_PLACED_OVERLAP", cell.path, cell.pointer,
                      "Placed cell '" + cell.id + "' overlaps blockage '" +
                          blockage.id + "'",
                      json(cell.id), json(blockage.id));
      }
    }
    for (const auto &pad : pads) {
      if (overlaps(cell, pad)) {
        checker.error("E_PLACED_OVERLAP", cell.path, cell.pointer,
                      "Placed cell '" + cell.id + "' overlaps pad '" + pad.id +
                          "'",
                      json(cell.id), json(pad.id));
      }
    }
  }

  for (size_t i = 0; i < placed.size(); ++i) {
    for (size_t j = i + 1; j < placed.size(); ++j) {
      if (overlaps(placed[i], placed[j])) {
        checker.error("E_PLACED_OVERLAP", placed[j].path, placed[j].pointer,
                      "Placed cell '" + placed[j].id + "' overlaps placed cell '" +
                          placed[i].id + "'",
                      json(placed[j].id), json(placed[i].id));
      }
    }
  }
}

std::vector<std::pair<int64_t, int64_t>>
freeIntervals(const RowInfo &row, const std::vector<RectInfo> &blockages,
              const DesignValues &design) {
  std::vector<std::pair<int64_t, int64_t>> intervals;
  if (!row.available || !row.geometry_valid) {
    return intervals;
  }

  const int64_t start = std::max<int64_t>(0, design.left_boundary);
  const int64_t end = std::min<int64_t>(row.width, design.right_boundary);
  if (start >= end) {
    return intervals;
  }
  intervals.emplace_back(start, end);

  for (const auto &blockage : blockages) {
    if (!blockage.hasArea()) {
      continue;
    }
    const int64_t occ_x1 = blockage.x;
    const int64_t occ_x2 = blockage.x + blockage.width;
    const bool vertical_overlap =
        blockage.y < row.y + row.height && blockage.y + blockage.height > row.y;
    if (!vertical_overlap) {
      continue;
    }

    std::vector<std::pair<int64_t, int64_t>> updated;
    updated.reserve(intervals.size() + 1);
    for (const auto &[x_start, x_end] : intervals) {
      if (occ_x2 <= x_start || occ_x1 >= x_end) {
        updated.emplace_back(x_start, x_end);
        continue;
      }
      if (occ_x1 > x_start) {
        updated.emplace_back(x_start, std::min(occ_x1, x_end));
      }
      if (occ_x2 < x_end) {
        updated.emplace_back(std::max(occ_x2, x_start), x_end);
      }
    }
    intervals = std::move(updated);
  }

  return intervals;
}

void checkFeasibility(const RowsResult &rows, const DesignValues &design,
                      const std::vector<RectInfo> &blockages,
                      const std::vector<CellInfo> &cells,
                      const ParamValues &params, Checker &checker) {
  int64_t max_interval = 0;
  int64_t usable_area = 0;
  bool any_usable_row = false;

  // Максимальная ширина свободного интервала и суммарная свободная площадь.
  for (const auto &row : rows.rows) {
    if (!row.available || !row.geometry_valid) {
      continue;
    }
    any_usable_row = true;
    const auto intervals = freeIntervals(row, blockages, design);
    for (const auto &[x_start, x_end] : intervals) {
      max_interval = std::max(max_interval, x_end - x_start);
      usable_area += (x_end - x_start) * row.height;
    }
  }

  int64_t total_cell_area = 0;
  for (const auto &cell : cells) {
    if (!cell.dims_valid) {
      continue;
    }
    total_cell_area += cell.width * cell.height;

    const int64_t width_for_rows =
        params.rotation_allowed ? std::min(cell.width, cell.height) : cell.width;
    const int64_t height_for_rows =
        params.rotation_allowed ? std::min(cell.width, cell.height) : cell.height;

    if (any_usable_row && width_for_rows > max_interval) {
      checker.error("E_CELL_WIDTH_EXCEEDS_ROWS", cell.path, cell.pointer,
                    "cell '" + cell.id +
                        "' is wider than every available row interval",
                    json(cell.width), json(max_interval));
    }

    if (any_usable_row && !params.allow_multistory &&
        height_for_rows > rows.max_height) {
      checker.error("E_CELL_HEIGHT_EXCEEDS_ROW", cell.path, cell.pointer,
                    "cell '" + cell.id +
                        "' is taller than the row height and "
                        "allow_multistory is false",
                    json(cell.height), json(rows.max_height));
    }
  }

  if (usable_area > 0 && total_cell_area > usable_area) {
    checker.warning("W_AREA_INFEASIBLE", "cells", "/cells",
                    "total cell area exceeds the available row area",
                    json(total_cell_area), json(usable_area));
  }
}

void validateNets(const json &root, Checker &checker,
                  const std::unordered_set<std::string> &cell_ids,
                  const std::unordered_set<std::string> &pad_ids) {
  auto nets_it = root.find("nets");
  if (nets_it == root.end()) {
    return;
  }
  if (!checker.isArray(*nets_it, "nets", "/nets")) {
    return;
  }

  std::unordered_map<std::string, std::string> first_net_id;

  for (size_t i = 0; i < nets_it->size(); ++i) {
    const json &j = (*nets_it)[i];
    const std::string path = indexPath("nets", i);
    const std::string pointer = indexPointer("/nets", i);

    if (!checker.isObject(j, path, pointer)) {
      continue;
    }

    std::string net_id;
    checker.getString(j, "net_id", path, pointer, net_id, true, "");
    if (!net_id.empty()) {
      auto inserted = first_net_id.emplace(net_id, path);
      if (!inserted.second) {
        checker.error("E_NET_DUPLICATE_ID", fieldPath(path, "net_id"),
                      fieldPointer(pointer, "net_id"),
                      "Duplicate net id '" + net_id + "'; first defined at " +
                          inserted.first->second,
                      json(net_id), json(inserted.first->second));
      }
    }

    std::vector<std::string> terminals;
    bool has_cells_array = false;

    auto cells_it = j.find("cells");
    if (cells_it == j.end()) {
      checker.error("E_NET_MISSING_CELLS", fieldPath(path, "cells"),
                    fieldPointer(pointer, "cells"),
                    "net must contain a 'cells' array");
    } else if (!checker.isArray(*cells_it, fieldPath(path, "cells"),
                                fieldPointer(pointer, "cells"))) {
      // diagnostic already added
    } else {
      has_cells_array = true;
      for (size_t k = 0; k < cells_it->size(); ++k) {
        const json &terminal = (*cells_it)[k];
        const std::string terminal_path =
            indexPath(fieldPath(path, "cells"), k);
        const std::string terminal_pointer =
            indexPointer(fieldPointer(pointer, "cells"), k);
        if (!terminal.is_string()) {
          checker.error("E_TYPE_STRING", terminal_path, terminal_pointer,
                        "net terminal must be a string", terminal,
                        json("string"));
          continue;
        }
        const std::string name = terminal.get<std::string>();
        if (cell_ids.find(name) == cell_ids.end() &&
            pad_ids.find(name) == pad_ids.end()) {
          checker.error("E_NET_UNKNOWN_REFERENCE", terminal_path,
                        terminal_pointer,
                        "net references unknown object '" + name + "'", name,
                        json("cell or pad id"));
          continue;
        }
        terminals.push_back(name);
      }
    }

    auto pads_it = j.find("pads");
    if (pads_it != j.end()) {
      if (!checker.isArray(*pads_it, fieldPath(path, "pads"),
                           fieldPointer(pointer, "pads"))) {
        // diagnostic already added
      } else {
        if (!pads_it->empty()) {
          checker.warning("W_NET_PADS_IGNORED", fieldPath(path, "pads"),
                          fieldPointer(pointer, "pads"),
                          "net.pads is not supported by the C++ parser and "
                          "will be ignored");
        }
        for (size_t k = 0; k < pads_it->size(); ++k) {
          const json &pad = (*pads_it)[k];
          const std::string pad_path = indexPath(fieldPath(path, "pads"), k);
          const std::string pad_pointer =
              indexPointer(fieldPointer(pointer, "pads"), k);
          if (!pad.is_string()) {
            checker.error("E_TYPE_STRING", pad_path, pad_pointer,
                          "net pad must be a string", pad, json("string"));
            continue;
          }
          const std::string pad_name = pad.get<std::string>();
          if (pad_ids.find(pad_name) == pad_ids.end()) {
            checker.warning("W_NET_PAD_UNKNOWN", pad_path, pad_pointer,
                            "net.pads references unknown pad '" + pad_name +
                                "'",
                            pad_name, json("pad id"));
          }
        }
      }
    }

    double weight = 1.0;
    const bool weight_valid = checker.getDouble(
        j, "weight", path, pointer, weight, false, 1.0);
    if (weight_valid) {
      if (weight <= 0.0) {
        checker.error("E_NET_NONPOSITIVE_WEIGHT", fieldPath(path, "weight"),
                      fieldPointer(pointer, "weight"),
                      "net weight must be greater than zero", json(weight),
                      json("> 0"));
      } else {
        const double scaled = weight * static_cast<double>(WEIGHT_SCALE);
        if (scaled > static_cast<double>(kInt32Max)) {
          checker.error("E_NET_WEIGHT_OVERFLOW", fieldPath(path, "weight"),
                        fieldPointer(pointer, "weight"),
                        "scaled net weight does not fit into int32_t",
                        json(weight), json("<= INT32_MAX / WEIGHT_SCALE"));
        }
      }
    }

    if (has_cells_array) {
      std::unordered_set<std::string> unique_terminals;
      bool duplicate = false;
      for (const auto &terminal : terminals) {
        if (!unique_terminals.insert(terminal).second) {
          duplicate = true;
        }
      }
      if (duplicate) {
        checker.warning("W_NET_DUPLICATE_TERMINAL", fieldPath(path, "cells"),
                        fieldPointer(pointer, "cells"),
                        "net contains duplicate terminals");
      }
      if (unique_terminals.empty()) {
        checker.warning("W_NET_EMPTY", fieldPath(path, "cells"),
                        fieldPointer(pointer, "cells"),
                        "net has no terminals");
      } else if (unique_terminals.size() == 1) {
        checker.warning("W_NET_SINGLE_TERMINAL", fieldPath(path, "cells"),
                        fieldPointer(pointer, "cells"),
                        "net has only one terminal");
      }
    }
  }
}

} // namespace

bool ValidationReport::ok() const noexcept {
  return std::none_of(diagnostics.begin(), diagnostics.end(),
                      [](const Diagnostic &d) {
                        return d.severity == Severity::Error;
                      });
}

std::size_t ValidationReport::errorCount() const noexcept {
  return static_cast<std::size_t>(std::count_if(
      diagnostics.begin(), diagnostics.end(), [](const Diagnostic &d) {
        return d.severity == Severity::Error;
      }));
}

std::size_t ValidationReport::warningCount() const noexcept {
  return static_cast<std::size_t>(std::count_if(
      diagnostics.begin(), diagnostics.end(), [](const Diagnostic &d) {
        return d.severity == Severity::Warning;
      }));
}

bool ValidationReport::hasCode(const std::string &code) const noexcept {
  return std::any_of(diagnostics.begin(), diagnostics.end(),
                     [&code](const Diagnostic &d) { return d.code == code; });
}

void ValidationReport::add(Diagnostic diagnostic) {
  diagnostics.push_back(std::move(diagnostic));
}

void ValidationReport::sort() {
  std::stable_sort(diagnostics.begin(), diagnostics.end(),
                   [](const Diagnostic &a, const Diagnostic &b) {
                     if (a.severity != b.severity) {
                       return a.severity == Severity::Error;
                     }
                     if (a.path != b.path) {
                       return a.path < b.path;
                     }
                     return a.code < b.code;
                   });
}

nlohmann::json ValidationReport::toJson(const std::string &source) const {
  nlohmann::json out;
  out["schema_version"] = 1;
  out["source"] = source;

  const std::size_t errors = errorCount();
  const std::size_t warnings = warningCount();
  if (errors > 0) {
    out["status"] = "invalid";
  } else if (warnings > 0) {
    out["status"] = "valid_with_warnings";
  } else {
    out["status"] = "valid";
  }

  out["summary"] = {{"errors", errors},
                    {"warnings", warnings},
                    {"total", diagnostics.size()}};

  nlohmann::json entries = nlohmann::json::array();
  for (const auto &d : diagnostics) {
    nlohmann::json entry;
    entry["severity"] = d.severity == Severity::Error ? "error" : "warning";
    entry["stage"] = d.stage;
    entry["code"] = d.code;
    entry["path"] = d.path;
    entry["pointer"] = d.pointer;
    entry["message"] = d.message;
    if (!d.actual.is_null()) {
      entry["actual"] = d.actual;
    }
    if (!d.expected.is_null()) {
      entry["expected"] = d.expected;
    }
    entries.push_back(std::move(entry));
  }
  out["errors"] = std::move(entries);
  return out;
}

void ValidationReport::print(std::ostream &out) const {
  if (diagnostics.empty()) {
    out << "No validation diagnostics.\n";
    return;
  }
  for (const auto &d : diagnostics) {
    out << (d.severity == Severity::Error ? "[error]   " : "[warning] ")
        << d.code << " " << d.path << ": " << d.message << "\n";
  }
  out << "Errors: " << errorCount() << ", warnings: " << warningCount() << "\n";
}

ValidationReport Verificator::validate(const nlohmann::json &document,
                                       const std::string & /*source*/) {
  ValidationReport report;
  Checker checker(report);

  if (!document.is_object()) {
    checker.error("E_ROOT_TYPE", "$", "", "root JSON value must be an object",
                  document, json("object"));
    report.sort();
    return report;
  }
  if (document.empty()) {
    checker.error("E_ROOT_EMPTY", "$", "", "root JSON object must not be empty");
  }

  const DesignValues design = validateDesign(document, checker);
  const ParamValues params = validateParams(document, design, checker);
  const RowsResult rows = validateRows(document, design, checker);

  Registry registry;
  std::unordered_set<std::string> cell_ids;
  std::unordered_set<std::string> pad_ids;
  std::unordered_set<std::string> types;
  std::vector<RectInfo> placed_rects;

  const std::vector<RectInfo> blockages =
      validateBlockages(document, design, checker, registry);
  const std::vector<RectInfo> pads =
      validatePads(document, design, checker, registry, pad_ids);
  const std::vector<CellInfo> cells =
      validateCells(document, design, checker, registry, cell_ids,
                    placed_rects, types);

  checkFixedOverlaps(blockages, pads, checker);
  checkPlacedOverlaps(placed_rects, blockages, pads, checker);
  checkFeasibility(rows, design, blockages, cells, params, checker);
  validateNets(document, checker, cell_ids, pad_ids);

  report.sort();
  return report;
}

ValidationReport Verificator::loadAndValidate(const std::string &filepath,
                                              nlohmann::json &out_document) {
  ValidationReport report;
  Checker checker(report);

  std::ifstream file(filepath);
  if (!file.is_open()) {
    checker.error("E_FILE_OPEN", "$", "",
                  "Cannot open input file '" + filepath + "'");
    return report;
  }

  const std::string text((std::istreambuf_iterator<char>(file)),
                         std::istreambuf_iterator<char>());
  try {
    out_document = json::parse(text);
  } catch (const json::parse_error &e) {
    size_t line = 1;
    size_t column = 1;
    const size_t byte = e.byte;
    for (size_t i = 0; i < byte && i < text.size(); ++i) {
      if (text[i] == '\n') {
        ++line;
        column = 1;
      } else {
        ++column;
      }
    }
    checker.error("E_JSON_SYNTAX", "$", "",
                  std::string("Invalid JSON syntax: ") + e.what(),
                  json({{"line", line}, {"column", column}, {"byte", byte}}));
    return report;
  } catch (const std::exception &e) {
    checker.error("E_JSON_SYNTAX", "$", "",
                  std::string("Cannot parse JSON: ") + e.what());
    return report;
  }

  report = validate(out_document, filepath);
  return report;
}

ValidationReport Verificator::validateFile(const std::string &filepath) {
  nlohmann::json document;
  return loadAndValidate(filepath, document);
}

std::optional<std::string>
Verificator::writeReportJson(const std::string &filepath,
                             const ValidationReport &report,
                             const std::string &source) {
  const fs::path path(filepath);

  std::error_code ec;
  if (path.has_parent_path()) {
    fs::create_directories(path.parent_path(), ec);
    if (ec) {
      return "cannot create directory '" + path.parent_path().string() +
             "': " + ec.message();
    }
  }

  fs::path temporary = path;
  temporary += ".tmp";

  {
    std::ofstream output(temporary);
    if (!output.is_open()) {
      return "cannot open '" + temporary.string() + "' for writing";
    }
    output << report.toJson(source).dump(2) << '\n';
    output.flush();
    if (!output) {
      output.close();
      fs::remove(temporary, ec);
      return "cannot write '" + temporary.string() + "'";
    }
  }

  fs::rename(temporary, path, ec);
  if (ec) {
    fs::remove(temporary, ec);
    return "cannot replace '" + path.string() + "': " + ec.message();
  }

  return std::nullopt;
}

} // namespace tetris
