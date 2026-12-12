/**
 * @file test_regression.cpp
 * @brief Регрессионные проверки: размещение эталонного файла и round-trip JSON.
 */

#include "DataBase.h"
#include "Parser.h"
#include "algoritm.hpp"

#include <gtest/gtest.h>
#include <sstream>
#include <string>

#ifndef TEST_DATA_DIR
#define TEST_DATA_DIR "Test"
#endif

namespace tetris::testing {

TEST(RegressionTest, ExampleFixtureIsPlacedAndRoundTrips) {
  const std::string path = std::string(TEST_DATA_DIR) + "/example_1.json";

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
  const std::string path = std::string(TEST_DATA_DIR) + "/example_1.json";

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

} // namespace tetris::testing
