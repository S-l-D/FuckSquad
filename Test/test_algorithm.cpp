/**
 * @file test_algorithm.cpp
 * @brief Модульные тесты жадного алгоритма размещения.
 */

#include "DataBase.h"
#include "Parser.h"
#include "algoritm.hpp"

#include <gtest/gtest.h>
#include <sstream>
#include <string>

namespace tetris::testing {

TEST(AlgorithmTest, PlacesAllCells) {
  const std::string json = R"({
    "design": {
      "chip_width": 200, "chip_height": 120, "row_height": 40,
      "row_spacing": 0, "grid_size": 5,
      "left_boundary": 0, "right_boundary": 200,
      "top_boundary": 120, "bottom_boundary": 0
    },
    "cells": [
      {"id": "C1", "width": 30, "height": 40},
      {"id": "C2", "width": 20, "height": 40},
      {"id": "C3", "width": 50, "height": 40}
    ],
    "nets": [
      {"net_id": "N1", "cells": ["C1", "C2", "C3"], "weight": 1.0}
    ]
  })";

  std::istringstream stream(json);
  DataBase db;
  ASSERT_NO_THROW(Parser::parseStream(stream, db));
  ASSERT_TRUE(plasment(db));

  for (const auto &cell : db.cells) {
    if (cell.isStdCell()) {
      EXPECT_TRUE(cell.isPlaced());
      EXPECT_GE(cell.x, 0);
      EXPECT_GE(cell.y, 0);
      EXPECT_LE(cell.x + cell.width, db.design.chip_width);
      EXPECT_LE(cell.y + cell.height, db.design.chip_height);
    }
  }
}

TEST(AlgorithmTest, ReturnsFalseWhenCellCannotFit) {
  const std::string json = R"({
    "design": {
      "chip_width": 50, "chip_height": 40, "row_height": 40,
      "row_spacing": 0, "grid_size": 5,
      "left_boundary": 0, "right_boundary": 50,
      "top_boundary": 40, "bottom_boundary": 0
    },
    "cells": [
      {"id": "C1", "width": 100, "height": 40}
    ]
  })";

  std::istringstream stream(json);
  DataBase db;
  ASSERT_NO_THROW(Parser::parseStream(stream, db));
  EXPECT_FALSE(plasment(db));
}

TEST(AlgorithmTest, PlacesCellAfterBlockage) {
  const std::string json = R"({
    "design": {
      "chip_width": 100, "chip_height": 40, "row_height": 40,
      "row_spacing": 0, "grid_size": 5,
      "left_boundary": 0, "right_boundary": 100,
      "top_boundary": 40, "bottom_boundary": 0
    },
    "blockages": [
      {"id": "B1", "x": 0, "y": 0, "width": 50, "height": 40}
    ],
    "cells": [
      {"id": "C1", "width": 40, "height": 40}
    ]
  })";

  std::istringstream stream(json);
  DataBase db;
  ASSERT_NO_THROW(Parser::parseStream(stream, db));
  ASSERT_TRUE(plasment(db));

  const int32_t cid = db.findCellId("C1");
  ASSERT_GE(cid, 0);
  EXPECT_TRUE(db.cells[static_cast<size_t>(cid)].isPlaced());
  EXPECT_GE(db.cells[static_cast<size_t>(cid)].x, 50);
}

} // namespace tetris::testing
