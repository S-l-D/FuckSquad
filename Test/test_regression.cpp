/**
 * @file test_regression.cpp
 * @brief Регрессионные проверки: размещение эталонного файла и round-trip JSON.
 */

#include "DataBase.h"
#include "Parser.h"
#include "Verificator.hpp"
#include "algoritm.hpp"

#include <gtest/gtest.h>
#include <sstream>
#include <string>

#ifndef TEST_DATA_DIR
#define TEST_DATA_DIR "Test"
#endif

namespace tetris::testing {

TEST(RegressionTest, ExampleFixtureIsPlacedAndRoundTrips) {
  const std::string path = std::string(TEST_DATA_DIR) + "/test_02_tetris.json";

  DataBase db;
  ASSERT_NO_THROW(Parser::parseFile(path, db));
  const size_t original_cell_count = db.cells.size();
  ASSERT_GT(original_cell_count, 0u);

  ASSERT_TRUE(plasment(db));
  for (const auto &cell : db.cells) {
    if (cell.isStdCell()) {
      EXPECT_TRUE(cell.isPlaced());
    }
  }

  std::ostringstream output;
  ASSERT_NO_THROW(Parser::writeStream(output, db));

  std::istringstream input(output.str());
  DataBase reparsed;
  ASSERT_NO_THROW(Parser::parseStream(input, reparsed));
  ASSERT_EQ(reparsed.cells.size(), original_cell_count);

  for (size_t id = 0; id < db.cells.size(); ++id) {
    const Cell &original = db.cells[id];
    if (!original.isStdCell()) {
      continue;
    }
    const int32_t reparsed_id = reparsed.findCellId(db.id_to_name[id]);
    ASSERT_GE(reparsed_id, 0) << db.id_to_name[id];
    const Cell &restored = reparsed.cells[static_cast<size_t>(reparsed_id)];
    EXPECT_EQ(restored.x, original.x);
    EXPECT_EQ(restored.y, original.y);
    EXPECT_TRUE(restored.isPlaced());
  }
}

TEST(RegressionTest, PlacementIsDeterministic) {
  const std::string path = std::string(TEST_DATA_DIR) + "/test_05_tetris.json";

  DataBase first;
  DataBase second;
  ASSERT_NO_THROW(Parser::parseFile(path, first));
  ASSERT_NO_THROW(Parser::parseFile(path, second));
  ASSERT_TRUE(plasment(first));
  ASSERT_TRUE(plasment(second));

  ASSERT_EQ(first.cells.size(), second.cells.size());
  for (size_t id = 0; id < first.cells.size(); ++id) {
    EXPECT_EQ(first.cells[id].x, second.cells[id].x);
    EXPECT_EQ(first.cells[id].y, second.cells[id].y);
  }
}

TEST(RegressionTest, MultistoryFixtureDoesNotOverlapInAnyMode) {
  const std::string path = std::string(TEST_DATA_DIR) + "/test_05_tetris.json";

  for (const char *mode : {"skyline_height", "skyline_area", "hpwl", "combined"}) {
    SCOPED_TRACE(mode);
    DataBase db;
    ASSERT_NO_THROW(Parser::parseFile(path, db));
    db.params.cost_function = mode;
    ASSERT_TRUE(plasment(db));

    for (size_t i = 0; i < db.cells.size(); ++i) {
      const auto &a = db.cells[i];
      if (!a.isStdCell()) {
        continue;
      }
      ASSERT_TRUE(a.isPlaced());
      EXPECT_EQ(a.x % db.params.site_width, 0);
      EXPECT_GE(a.y, db.design.bottom_boundary);
      EXPECT_LE(a.y + a.height, db.design.top_boundary);
      for (size_t j = i + 1; j < db.cells.size(); ++j) {
        const auto &b = db.cells[j];
        if (b.isStdCell()) {
          EXPECT_TRUE(a.x + a.width <= b.x || b.x + b.width <= a.x ||
                      a.y + a.height <= b.y || b.y + b.height <= a.y)
              << db.id_to_name[i] << " overlaps " << db.id_to_name[j];
        }
      }
    }

    std::ostringstream output;
    ASSERT_NO_THROW(Parser::writeStream(output, db));
    const auto document = nlohmann::json::parse(output.str());
    EXPECT_EQ(document.at("tetris_params").at("cost_function"), mode);
    EXPECT_TRUE(Verificator::validate(document, path).ok());
  }
}

} // namespace tetris::testing
