/**
 * @file test_verificator.cpp
 * @brief Тесты верификатора входного JSON: накопление всех ошибок и errors.json.
 */

#include "Verificator.hpp"

#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>
#include <string>

#ifndef TEST_DATA_DIR
#define TEST_DATA_DIR "Test"
#endif

namespace tetris::testing {

namespace {

std::string fixturePath(const std::string &name) {
  return std::string(TEST_DATA_DIR) + "/" + name;
}

std::string minimalValidJson() {
  return R"({
    "design": {
      "chip_width": 200,
      "chip_height": 80,
      "row_height": 40,
      "row_spacing": 0,
      "grid_size": 5,
      "left_boundary": 0,
      "right_boundary": 200,
      "top_boundary": 80,
      "bottom_boundary": 0
    },
    "cells": [
      {"id": "C1", "width": 30, "height": 40, "type": "NAND2", "priority": 3}
    ]
  })";
}

} // namespace

TEST(VerificatorTest, ValidFixtureHasNoErrors) {
  const ValidationReport report =
      Verificator::validateFile(fixturePath("test_02_tetris.json"));

  EXPECT_TRUE(report.ok());
  EXPECT_EQ(report.errorCount(), 0u);
  EXPECT_FALSE(report.hasCode("E_JSON_SYNTAX"));
}

TEST(VerificatorTest, ReportsAllErrorsFromInvalidFixture) {
  const ValidationReport report =
      Verificator::validateFile(fixturePath("test_03_tetris.json"));

  EXPECT_FALSE(report.ok());

  // Ошибки из test_03_tetris.json должны быть собраны за один проход.
  EXPECT_TRUE(report.hasCode("E_DUPLICATE_ID"));
  EXPECT_TRUE(report.hasCode("E_CELL_NONPOSITIVE_WIDTH"));
  EXPECT_TRUE(report.hasCode("E_NET_UNKNOWN_REFERENCE"));
  EXPECT_TRUE(report.hasCode("E_NET_NONPOSITIVE_WEIGHT"));

  // Предупреждения не должны блокировать отчёт.
  EXPECT_TRUE(report.hasCode("W_NET_DUPLICATE_TERMINAL"));
  EXPECT_TRUE(report.hasCode("W_NET_EMPTY"));
  EXPECT_TRUE(report.hasCode("W_NET_SINGLE_TERMINAL"));

  EXPECT_EQ(report.errorCount(), 4u);
  EXPECT_GE(report.warningCount(), 3u);
}

TEST(VerificatorTest, MalformedJsonReportsSingleSyntaxError) {
  const std::filesystem::path path =
      std::filesystem::temp_directory_path() / "tetric_bad_json_test.json";
  {
    std::ofstream out(path);
    out << R"({"design": {"chip_width": )";
  }

  const ValidationReport report = Verificator::validateFile(path.string());
  std::filesystem::remove(path);

  EXPECT_FALSE(report.ok());
  EXPECT_EQ(report.errorCount(), 1u);
  EXPECT_TRUE(report.hasCode("E_JSON_SYNTAX"));
}

TEST(VerificatorTest, AcceptsIntegralFloatsAndRejectsFractional) {
  nlohmann::json json = nlohmann::json::parse(minimalValidJson());
  json["design"]["chip_width"] = 200.0;
  json["cells"][0]["width"] = 30.0;

  EXPECT_TRUE(Verificator::validate(json, "inline").ok());

  json["cells"][0]["width"] = 30.5;
  const ValidationReport fractional =
      Verificator::validate(json, "inline");
  EXPECT_FALSE(fractional.ok());
  EXPECT_TRUE(fractional.hasCode("E_NUMBER_FRACTIONAL"));
}

TEST(VerificatorTest, CoordinatesWithoutPlacedIsWarning) {
  nlohmann::json json = nlohmann::json::parse(minimalValidJson());
  json["cells"][0]["x"] = 10;
  json["cells"][0]["y"] = 0;

  const ValidationReport report = Verificator::validate(json, "inline");
  EXPECT_TRUE(report.ok());
  EXPECT_TRUE(report.hasCode("W_PLACED_INCONSISTENT"));
}

TEST(VerificatorTest, NetPadsAreWarnedAndIgnored) {
  nlohmann::json json = nlohmann::json::parse(minimalValidJson());
  json["pad_locations"] = {{{"id", "PAD_LEFT"}, {"x", 0}, {"y", 40}}};
  json["nets"] = {{{"net_id", "N1"},
                   {"cells", {"C1"}},
                   {"pads", {"PAD_LEFT"}},
                   {"weight", 1.0}}};

  const ValidationReport report = Verificator::validate(json, "inline");
  EXPECT_TRUE(report.ok());
  EXPECT_TRUE(report.hasCode("W_NET_PADS_IGNORED"));
}

TEST(VerificatorTest, OverlappingBlockagesAreErrors) {
  nlohmann::json json = nlohmann::json::parse(minimalValidJson());
  json["blockages"] = {
      {{"id", "B1"}, {"x", 0}, {"y", 0}, {"width", 50}, {"height", 40}},
      {{"id", "B2"}, {"x", 25}, {"y", 0}, {"width", 50}, {"height", 40}}};

  const ValidationReport report = Verificator::validate(json, "inline");
  EXPECT_FALSE(report.ok());
  EXPECT_TRUE(report.hasCode("E_BLOCKAGE_OVERLAP"));
}

TEST(VerificatorTest, AcceptsAllPlacementCosts) {
  auto json = nlohmann::json::parse(minimalValidJson());
  for (const char *mode : {"skyline_height", "skyline_area", "hpwl", "combined"}) {
    SCOPED_TRACE(mode);
    json["tetris_params"] = {{"cost_function", mode}};
    EXPECT_TRUE(Verificator::validate(json, "inline").ok());
  }
  json["tetris_params"] = {{"cost_function", "unknown"}};
  EXPECT_TRUE(Verificator::validate(json, "inline").hasCode(
      "E_PARAM_UNKNOWN_COST_FUNCTION"));
}

TEST(VerificatorTest, TallCellRequiresMultistory) {
  nlohmann::json json = nlohmann::json::parse(minimalValidJson());
  json["cells"][0]["height"] = 80;

  EXPECT_TRUE(Verificator::validate(json, "inline").hasCode(
      "E_CELL_HEIGHT_EXCEEDS_ROW"));

  json["tetris_params"] = {{"allow_multistory", true}};
  EXPECT_FALSE(Verificator::validate(json, "inline").hasCode(
      "E_CELL_HEIGHT_EXCEEDS_ROW"));
}

TEST(VerificatorTest, PlacedCellsMustNotOverlap) {
  nlohmann::json json = nlohmann::json::parse(minimalValidJson());
  json["cells"] = {
      {{"id", "C1"}, {"width", 30}, {"height", 40}, {"placed", true}, {"x", 0}, {"y", 0}},
      {{"id", "C2"}, {"width", 30}, {"height", 40}, {"placed", true}, {"x", 10}, {"y", 0}}};

  const ValidationReport report = Verificator::validate(json, "inline");
  EXPECT_FALSE(report.ok());
  EXPECT_TRUE(report.hasCode("E_PLACED_OVERLAP"));
}

TEST(VerificatorTest, PlacedCellMustStayInsideChip) {
  nlohmann::json json = nlohmann::json::parse(minimalValidJson());
  json["cells"][0]["placed"] = true;
  json["cells"][0]["x"] = 190;
  json["cells"][0]["y"] = 0;

  const ValidationReport report = Verificator::validate(json, "inline");
  EXPECT_FALSE(report.ok());
  EXPECT_TRUE(report.hasCode("E_CELL_OUT_OF_BOUNDS"));
}

TEST(VerificatorTest, BooleanInNumericFieldIsTypeErrorWithoutCascade) {
  nlohmann::json json = nlohmann::json::parse(minimalValidJson());
  json["design"]["chip_width"] = true;

  const ValidationReport report = Verificator::validate(json, "inline");
  EXPECT_FALSE(report.ok());
  EXPECT_TRUE(report.hasCode("E_TYPE_NUMBER"));
  // Не должно быть вторичной ошибки о неположительной ширине.
  EXPECT_FALSE(report.hasCode("E_DESIGN_NONPOSITIVE_CHIP_WIDTH"));
}

TEST(VerificatorTest, KeepsDiagnosticStageInReport) {
  ValidationReport report;
  Diagnostic placement;
  placement.severity = Severity::Error;
  placement.code = "E_PLACEMENT_FAILED";
  placement.stage = "placement";
  placement.path = "cells";
  placement.pointer = "/cells";
  placement.message = "partial placement";
  report.add(std::move(placement));

  const nlohmann::json written = report.toJson("inline");
  ASSERT_EQ(written.at("errors").size(), 1u);
  EXPECT_EQ(written.at("errors")[0].at("stage").get<std::string>(),
            "placement");
  EXPECT_EQ(written.at("status").get<std::string>(), "invalid");
}

TEST(VerificatorTest, WritesStructuredErrorsJson) {
  const ValidationReport report =
      Verificator::validateFile(fixturePath("test_03_tetris.json"));
  const std::filesystem::path path =
      std::filesystem::temp_directory_path() / "tetric_errors_test.json";

  const auto write_error = Verificator::writeReportJson(
      path.string(), report, fixturePath("test_03_tetris.json"));
  ASSERT_FALSE(write_error.has_value());

  std::ifstream input(path);
  nlohmann::json written;
  input >> written;
  std::filesystem::remove(path);

  EXPECT_EQ(written.at("schema_version").get<int>(), 1);
  EXPECT_EQ(written.at("status").get<std::string>(), "invalid");
  EXPECT_GE(written.at("summary").at("errors").get<size_t>(), 1u);
  EXPECT_TRUE(written.at("errors").is_array());
  EXPECT_FALSE(written.at("errors").empty());
  EXPECT_TRUE(written.at("errors")[0].contains("code"));
  EXPECT_TRUE(written.at("errors")[0].contains("severity"));
  EXPECT_TRUE(written.at("errors")[0].contains("path"));
}

} // namespace tetris::testing
