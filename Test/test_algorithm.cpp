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

TEST(AlgorithmTest, MultistoryUsesCommonIntervalsAndReservesBothRows) {
  const std::string json = R"({
    "design": {"chip_width": 40, "chip_height": 120, "row_height": 40,
               "grid_size": 5},
    "rows": [
      {"id": "R3", "y": 80}, {"id": "R1", "y": 0}, {"id": "R2", "y": 40}
    ],
    "blockages": [{"id": "B1", "x": 0, "y": 40, "width": 12, "height": 40}],
    "cells": [
      {"id": "Tall", "width": 25, "height": 80, "priority": 3},
      {"id": "Short", "width": 25, "height": 40, "priority": 2}
    ],
    "pad_locations": [{"id": "Pad", "x": 15, "y": 0}],
    "nets": [{"net_id": "N1", "cells": ["Tall", "Pad"]}],
    "tetris_params": {"allow_multistory": true, "ordering_strategy": "priority"}
  })";

  for (const char *mode : {"skyline_height", "skyline_area", "hpwl", "combined"}) {
    SCOPED_TRACE(mode);
    std::istringstream input(json);
    DataBase db;
    ASSERT_NO_THROW(Parser::parseStream(input, db));
    db.params.cost_function = mode;
    ASSERT_TRUE(plasment(db));

    // Tall starts in the lower search block and extends into the upper one.
    const auto &tall = db.cells.at(db.findCellId("Tall"));
    const auto &short_cell = db.cells.at(db.findCellId("Short"));
    EXPECT_EQ(tall.x, 15);
    EXPECT_EQ(tall.y, 0);
    EXPECT_EQ(short_cell.y, 80);
  }
}

TEST(AlgorithmTest, MultistoryCannotCrossAGapOrUnavailableRow) {
  for (bool gap : {true, false}) {
    DataBase db;
    db.design = {40, 100, 40, gap ? 10 : 0, 5, 0, 40, 100, 0};
    db.params.allow_multistory = true;
    db.rows.push_back({"R1", 0, 40, 40, true, {}});
    db.rows.push_back({"R2", gap ? 50 : 40, 40, 40, gap, {}});
    Cell tall;
    tall.width = 25;
    tall.height = 80;
    db.addCell("Tall", std::move(tall));
    db.initRowsAndBlockages();
    EXPECT_FALSE(plasment(db));
    EXPECT_FALSE(db.cells.front().isPlaced());
  }
}

TEST(AlgorithmTest, CostFunctionsChooseDifferentPositions) {
  const std::string json = R"({
    "design": {"chip_width": 100, "chip_height": 80, "row_height": 40,
               "grid_size": 5},
    "cells": [
      {"id": "Existing", "width": 20, "height": 40, "x": 40, "y": 40,
       "placed": true},
      {"id": "New", "width": 20, "height": 40}
    ],
    "pad_locations": [{"id": "Pad", "x": 100, "y": 80}],
    "nets": [{"net_id": "N1", "cells": ["New", "Pad"]}]
  })";
  struct Expected {
    const char *mode;
    int32_t x;
    int32_t y;
  };
  for (const auto &expected : {Expected{"skyline_height", 0, 0},
                               Expected{"skyline_area", 40, 0},
                               Expected{"hpwl", 80, 40},
                               Expected{"combined", 80, 40}}) {
    SCOPED_TRACE(expected.mode);
    std::istringstream input(json);
    DataBase db;
    ASSERT_NO_THROW(Parser::parseStream(input, db));
    db.params.cost_function = expected.mode;
    ASSERT_TRUE(plasment(db));
    const auto &cell = db.cells.at(db.findCellId("New"));
    EXPECT_EQ(cell.x, expected.x);
    EXPECT_EQ(cell.y, expected.y);
    if (db.params.cost_function == "combined") {
      EXPECT_TRUE(db.rows.front().canPlaceAt(0, cell.width));
    }
  }
}

TEST(AlgorithmTest, CombinedPrefersLowerHeightEvenWithWorseHpwl) {
  std::istringstream input(R"({
    "design": {"chip_width": 100, "chip_height": 80, "row_height": 40,
               "grid_size": 5},
    "cells": [{"id": "New", "width": 20, "height": 40}],
    "pad_locations": [{"id": "Pad", "x": 100, "y": 80}],
    "nets": [{"net_id": "N1", "cells": ["New", "Pad"]}],
    "tetris_params": {"cost_function": "combined"}
  })");
  DataBase db;
  ASSERT_NO_THROW(Parser::parseStream(input, db));
  ASSERT_TRUE(plasment(db));
  const auto &cell = db.cells.at(db.findCellId("New"));
  EXPECT_EQ(cell.x, 0);
  EXPECT_EQ(cell.y, 0);
  EXPECT_TRUE(db.rows.back().canPlaceAt(80, cell.width));
}

TEST(AlgorithmTest, FirstNetUsesOneBoundingBox) {
  std::istringstream input(R"({
    "design": {"chip_width": 100, "chip_height": 40, "row_height": 40,
               "grid_size": 5},
    "cells": [{"id": "New", "width": 20, "height": 40}],
    "pad_locations": [{"id": "L", "x": 0, "y": 0},
                      {"id": "R", "x": 100, "y": 40}],
    "nets": [{"net_id": "N1", "cells": ["New", "L", "R"], "weight": 2.0}]
  })");
  DataBase db;
  ASSERT_NO_THROW(Parser::parseStream(input, db));
  const auto &cell = db.cells.at(db.findCellId("New"));
  EXPECT_EQ(CalculateHPWL(cell, 80, 0, db), 140 * 2 * WEIGHT_SCALE);
}

} // namespace tetris::testing
